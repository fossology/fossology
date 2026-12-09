#!/usr/bin/env bash
set -o errexit -o nounset -o pipefail

IMAGE="${1:-fossology}"
MIN_PHP_VERSION="${2:-}"

docker run -i --rm --entrypoint "" -e "IMAGE=${IMAGE}" -e "MIN_PHP_VERSION=${MIN_PHP_VERSION}" "$IMAGE" bash -s <<'EOF'
set -o errexit -o nounset -o pipefail
export DEBIAN_FRONTEND=noninteractive

if [[ -n "${MIN_PHP_VERSION}" ]]; then
  if ! dpkg --validate-version -- "${MIN_PHP_VERSION}"; then
    echo "ERROR: Invalid MIN_PHP_VERSION '${MIN_PHP_VERSION}' (must be a valid Debian package version)." >&2
    exit 1
  fi
fi

if [[ ! -r /etc/os-release ]]; then
  echo "ERROR: Cannot determine OS release (/etc/os-release missing) in ${IMAGE}." >&2
  exit 1
fi

. /etc/os-release
if [[ "${ID:-}" != "debian" || -z "${VERSION_CODENAME:-}" ]]; then
  echo "ERROR: Expected Debian base image with VERSION_CODENAME in /etc/os-release, found ID='${ID:-}' VERSION_CODENAME='${VERSION_CODENAME:-}'." >&2
  exit 1
fi

security_suite="${VERSION_CODENAME}-security"

php_pkg_rows="$(
  dpkg-query -W -f='${Package}\t${source:Package}\t${Version}\t${db:Status-Abbrev}\n' \
    | awk -F'\t' '($1 ~ /^php/ || $1 ~ /^libapache2-mod-php/) && $4 ~ /^ii/ {print $1 "\t" $2 "\t" $3}'
)"

if [[ -z "${php_pkg_rows}" ]]; then
  echo "ERROR: No installed Debian PHP runtime packages found in ${IMAGE}." >&2
  exit 1
fi

core_php_count="$(printf '%s\n' "${php_pkg_rows}" | awk -F'\t' '$2 ~ /^php[0-9]+\.[0-9]+$/ {c++} END {print c+0}')"
has_cli="$(printf '%s\n' "${php_pkg_rows}" | awk -F'\t' '$1 ~ /^php[0-9]+\.[0-9]+-cli$/ {c++} END {print c+0}')"
has_apache_mod="$(printf '%s\n' "${php_pkg_rows}" | awk -F'\t' '$1 ~ /^libapache2-mod-php[0-9]+\.[0-9]+$/ {c++} END {print c+0}')"

if [[ "${core_php_count}" -eq 0 || "${has_cli}" -eq 0 || "${has_apache_mod}" -eq 0 ]]; then
  echo "ERROR: Incomplete PHP runtime installation in ${IMAGE} (core=${core_php_count}, cli=${has_cli}, apache_mod=${has_apache_mod})." >&2
  exit 1
fi

apt-get update -o Acquire::Retries=3 -o APT::Update::Error-Mode=any

apt_policy="$(LC_ALL=C apt-cache policy)"
security_repo_sources="$(
  printf '%s\n' "${apt_policy}" | awk -v suite="${security_suite}" '
    /^[[:space:]]*-?[0-9]+[[:space:]]+.*Packages[[:space:]]*$/ {
      repo_line = $0
      next
    }
    /^[[:space:]]*release[[:space:]]+/ && repo_line != "" {
      meta = "," $0 ","
      gsub(/[[:space:]]+/, ",", meta)
      if (index(meta, ",o=Debian,") > 0 && index(meta, ",n=" suite ",") > 0) {
        sub(/^[[:space:]]*-?[0-9]+[[:space:]]+/, "", repo_line)
        sub(/[[:space:]]+$/, "", repo_line)
        if (!(repo_line in seen)) {
          seen[repo_line] = 1
          print repo_line
          found = 1
        }
      }
      repo_line = ""
    }
    END {
      if (!found) {
        exit 1
      }
    }
  '
)" || {
  echo "ERROR: Debian security repository '${security_suite}' is not active or has no package metadata in ${IMAGE}." >&2
  exit 1
}

while IFS= read -r sec_repo_src; do
  [[ -n "${sec_repo_src}" ]] || continue
  echo "Verified Debian security repository: ${sec_repo_src}"
done <<< "${security_repo_sources}"

failures=0
security_backed_core_pkgs=0
while IFS=$'\t' read -r pkg src_pkg installed; do
  [[ -n "${pkg}" ]] || continue
  pkg_policy="$(LC_ALL=C apt-cache policy "$pkg")"
  candidate="$(printf '%s\n' "${pkg_policy}" | awk '/^[[:space:]]*Candidate:/ {print $2; exit}')"
  sec_versions="$(
    printf '%s\n' "${pkg_policy}" | SEC_REPOS="${security_repo_sources}" awk '
      BEGIN {
        n = split(ENVIRON["SEC_REPOS"], arr, "\n")
        for (i = 1; i <= n; i++) {
          if (arr[i] != "") {
            sec[arr[i]] = 1
          }
        }
      }
      /^[[:space:]]*Version table:/ {
        in_table = 1
        next
      }
      !in_table {
        next
      }
      /^[[:space:]]*-?[0-9]+[[:space:]]+[^[:space:]]+\// {
        src = $0
        sub(/^[[:space:]]*-?[0-9]+[[:space:]]+/, "", src)
        sub(/[[:space:]]+$/, "", src)
        if ((src in sec) && cur_ver != "" && !(cur_ver in seen)) {
          seen[cur_ver] = 1
          print cur_ver
        }
        next
      }
      /^[[:space:]]*\*\*\*[[:space:]]+/ {
        cur_ver = $2
        next
      }
      /^[[:space:]]+[^[:space:]]+[[:space:]]+-?[0-9]+/ {
        cur_ver = $1
        next
      }
    '
  )"

  sec_display="none"
  if [[ -n "${sec_versions}" ]]; then
    sec_display="$(printf '%s\n' "${sec_versions}" | paste -sd ',' -)"
  fi

  echo "${pkg} (source=${src_pkg}): installed=${installed} candidate=${candidate:-none} security=${sec_display}"

  if [[ -z "${candidate}" || "${candidate}" == "(none)" ]]; then
    echo "ERROR: Unable to determine APT candidate version for ${pkg}." >&2
    failures=1
    continue
  fi

  if dpkg --compare-versions "${installed}" lt "${candidate}"; then
    echo "ERROR: ${pkg} is outdated (installed ${installed} < candidate ${candidate})." >&2
    failures=1
  fi

  if [[ -n "${sec_versions}" ]]; then
    if [[ "${src_pkg}" =~ ^php[0-9]+\.[0-9]+$ ]]; then
      security_backed_core_pkgs=$((security_backed_core_pkgs + 1))
    fi
    while IFS= read -r sec_ver; do
      [[ -n "${sec_ver}" ]] || continue
      if dpkg --compare-versions "${candidate}" lt "${sec_ver}"; then
        echo "ERROR: APT candidate ${candidate} for ${pkg} is older than ${security_suite} version ${sec_ver}." >&2
        failures=1
      fi
      if dpkg --compare-versions "${installed}" lt "${sec_ver}"; then
        echo "ERROR: ${pkg} is outdated against ${security_suite} (installed ${installed} < security ${sec_ver})." >&2
        failures=1
      fi
    done <<< "${sec_versions}"
  fi

  if [[ -n "${MIN_PHP_VERSION}" && "${src_pkg}" =~ ^php[0-9]+\.[0-9]+$ ]]; then
    if dpkg --compare-versions "${installed}" lt "${MIN_PHP_VERSION}"; then
      echo "ERROR: ${pkg} version ${installed} is below required minimum ${MIN_PHP_VERSION}." >&2
      failures=1
    fi
  fi
done <<< "${php_pkg_rows}"

echo "Core PHP runtime packages backed by ${security_suite}: ${security_backed_core_pkgs}"

if [[ "${failures}" -ne 0 ]]; then
  exit 1
fi
EOF
