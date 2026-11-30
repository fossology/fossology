from flask import Flask, request, redirect, url_for, session, render_template_string

app = Flask(__name__)
app.secret_key = "fossology-demo-secret-key"
app.config["MAX_CONTENT_LENGTH"] = 3 * 1024 * 1024  # 3 MB

USERS = {"admin": "admin123"}

LICENSES = {
    "MIT": ["mit license", "permission is hereby granted, free of charge"],
    "Apache-2.0": ["apache license", "apache-2.0"],
    "GPL": ["gnu general public license", "gpl-2.0", "gpl-3.0"],
    "LGPL": ["gnu lesser general public license", "lgpl"],
    "BSD": ["bsd license", "redistribution and use in source and binary forms"],
    "MPL-2.0": ["mozilla public license", "mpl-2.0"],
}

PAGE = """
<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Fossology</title>
<style>
  *{box-sizing:border-box}
  body{margin:0;font-family:Segoe UI,Arial,sans-serif;background:#f3f5f9;color:#1c2333}
  nav{background:#1f3a5f;color:#fff;padding:14px 28px;display:flex;align-items:center;justify-content:space-between}
  nav a{color:#fff;text-decoration:none;margin-left:18px;font-size:15px}
  nav .brand{font-size:20px;font-weight:700;margin:0}
  .wrap{max-width:760px;margin:40px auto;padding:0 20px}
  .card{background:#fff;border-radius:12px;padding:32px;box-shadow:0 2px 12px rgba(0,0,0,.08);margin-bottom:24px}
  h1{margin-top:0}
  .btn{display:inline-block;background:#2f6fed;color:#fff;border:0;padding:12px 22px;border-radius:8px;
       font-size:15px;cursor:pointer;text-decoration:none;margin-right:10px}
  .btn.alt{background:#e6ebf5;color:#1f3a5f}
  input[type=text],input[type=password],input[type=file]{width:100%;padding:11px;margin:6px 0 16px;
       border:1px solid #c5cddd;border-radius:8px;font-size:15px;background:#fff}
  label{font-weight:600;font-size:14px}
  .msg{padding:12px 16px;border-radius:8px;margin-bottom:16px}
  .err{background:#fde8e8;color:#9b1c1c}
  .ok{background:#e3f6ea;color:#166534}
  table{width:100%;border-collapse:collapse;margin-top:12px}
  th,td{text-align:left;padding:10px;border-bottom:1px solid #e3e8f2}
  .hint{color:#5b6477;font-size:13px}
  footer{text-align:center;color:#6b7488;font-size:13px;margin:30px 0}
</style>
</head>
<body>
<nav>
  <p class="brand">&#128269; Fossology</p>
  <div>
    <a href="{{ url_for('home') }}">Home</a>
    {% if user %}
      <a href="{{ url_for('upload') }}">Upload</a>
      <a href="{{ url_for('logout') }}">Logout ({{ user }})</a>
    {% else %}
      <a href="{{ url_for('login') }}">Login</a>
    {% endif %}
  </div>
</nav>
<div class="wrap">
{% if page == 'home' %}
  <div class="card">
    <h1>Open Source License Scanner</h1>
    <p>Upload a source file and Fossology-style scanning will check it for common
       open-source licenses such as MIT, Apache, GPL, LGPL, BSD and MPL.</p>
    {% if user %}
      <a class="btn" href="{{ url_for('upload') }}">Upload a file</a>
    {% else %}
      <a class="btn" href="{{ url_for('login') }}">Login</a>
      <a class="btn alt" href="{{ url_for('upload') }}">Upload a file</a>
    {% endif %}
  </div>
{% elif page == 'login' %}
  <div class="card">
    <h1>Login</h1>
    {% if error %}<div class="msg err">{{ error }}</div>{% endif %}
    <form method="post">
      <label>Username</label>
      <input type="text" name="username" required>
      <label>Password</label>
      <input type="password" name="password" required>
      <button class="btn" type="submit">Login</button>
    </form>
    <p class="hint">Demo account: username <b>admin</b>, password <b>admin123</b></p>
  </div>
{% elif page == 'upload' %}
  <div class="card">
    <h1>Upload &amp; Scan</h1>
    {% if error %}<div class="msg err">{{ error }}</div>{% endif %}
    <form method="post" enctype="multipart/form-data">
      <label>Choose a text or source file (max 3 MB)</label>
      <input type="file" name="file" required>
      <button class="btn" type="submit">Upload &amp; Scan</button>
    </form>
  </div>
  {% if result %}
  <div class="card">
    <h1>Scan result</h1>
    <div class="msg ok">Scan completed for <b>{{ result.name }}</b></div>
    <table>
      <tr><th>File name</th><td>{{ result.name }}</td></tr>
      <tr><th>Size</th><td>{{ result.size }} bytes</td></tr>
      <tr><th>Lines</th><td>{{ result.lines }}</td></tr>
      <tr><th>Licenses found</th>
          <td>{% if result.found %}{{ result.found | join(', ') }}{% else %}No known license text found{% endif %}</td></tr>
    </table>
  </div>
  {% endif %}
{% endif %}
</div>
<footer>Fossology demo project</footer>
</body>
</html>
"""


def render(page, **kw):
    return render_template_string(PAGE, page=page, user=session.get("user"), **kw)


@app.route("/")
def home():
    return render("home")


@app.route("/login", methods=["GET", "POST"])
def login():
    error = None
    if request.method == "POST":
        u = request.form.get("username", "").strip()
        p = request.form.get("password", "")
        if USERS.get(u) == p:
            session["user"] = u
            return redirect(url_for("upload"))
        error = "Invalid username or password."
    return render("login", error=error)


@app.route("/logout")
def logout():
    session.clear()
    return redirect(url_for("home"))


@app.route("/upload", methods=["GET", "POST"])
def upload():
    if not session.get("user"):
        return redirect(url_for("login"))
    error, result = None, None
    if request.method == "POST":
        f = request.files.get("file")
        if not f or not f.filename:
            error = "Please choose a file."
        else:
            data = f.read()
            text = data.decode("utf-8", errors="ignore").lower()
            found = [name for name, keys in LICENSES.items()
                     if any(k in text for k in keys)]
            result = {
                "name": f.filename,
                "size": len(data),
                "lines": text.count("\n") + (1 if text else 0),
                "found": found,
            }
    return render("upload", error=error, result=result)


@app.errorhandler(413)
def too_large(_):
    return render("upload", error="File is too large (max 3 MB)."), 413
