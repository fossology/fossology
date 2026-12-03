/*
 SPDX-FileCopyrightText: © 2026 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

$(document).ready(function () {
  var $view = $('#evidenceView');
  var pageUri = $view.data('page-uri');
  var currentPage = parseInt($view.data('current-page'), 10) || 0;
  var $menu = $('#evidenceContextMenu').appendTo('body');
  var labels = {};
  var hidden = {};
  var position = {};
  var selectedCategory = null;
  var activeId = null;
  var menuTarget = null;

  function itemsOf(category) {
    return evidenceData.filter(function (entry) {
      return entry.category === category;
    });
  }

  function markersOf(id) {
    return $('.evidence-item[data-evidence="' + id + '"]');
  }

  function renderList() {
    var $list = $('#evidenceList').empty();
    evidenceData.forEach(function (entry) {
      if (hidden[entry.category]) {
        return;
      }
      $('<li>')
        .attr('data-evidence', entry.id)
        .toggleClass('active', entry.id === activeId)
        .append($('<span class="evidence-list-type">').text(labels[entry.category]))
        .append(document.createTextNode(' ' + entry.text))
        .appendTo($list);
    });
  }

  function showPosition(category, index) {
    $('.evidence-summary tr[data-category] .evidence-position').text('');
    $('.evidence-summary tr[data-category="' + category + '"] .evidence-position')
      .text((index + 1) + ' / ');
  }

  function select(entry) {
    var items = itemsOf(entry.category);
    selectedCategory = entry.category;
    position[entry.category] = items.indexOf(entry);
    showPosition(entry.category, position[entry.category]);
    $('.evidence-summary tr').removeClass('table-active');
    $('.evidence-summary tr[data-category="' + entry.category + '"]').addClass('table-active');

    if (entry.page !== currentPage) {
      window.location.href = pageUri + '&page=' + entry.page + '#evidence-' + entry.id;
      return;
    }
    activeId = entry.id;
    $('.evidence-item.evidence-active').removeClass('evidence-active');
    var $markers = markersOf(entry.id).addClass('evidence-active');
    if ($markers.length) {
      $markers[0].scrollIntoView({block: 'center'});
    }
    $('#evidenceList li').removeClass('active');
    $('#evidenceList li[data-evidence="' + entry.id + '"]').addClass('active');
  }

  function step(category, direction) {
    var items = itemsOf(category);
    if (!items.length || hidden[category]) {
      return;
    }
    var index = position[category];
    if (index === undefined) {
      index = direction > 0 ? 0 : items.length - 1;
    } else {
      index = (index + direction + items.length) % items.length;
    }
    select(items[index]);
  }

  function setHidden(category, isHidden) {
    hidden[category] = isHidden;
    evidenceData.forEach(function (entry) {
      if (entry.category === category) {
        markersOf(entry.id).parent().toggleClass('evidence-hidden', isHidden);
      }
    });
    $('.evidence-summary tr[data-category="' + category + '"] .evidence-toggle')
      .prop('checked', !isHidden);
    renderList();
  }

  function copyText(text) {
    if (navigator.clipboard) {
      navigator.clipboard.writeText(text);
      return;
    }
    var $tmp = $('<textarea>').val(text).appendTo('body').select();
    document.execCommand('copy');
    $tmp.remove();
  }

  $('.evidence-summary').on('click', '.evidence-prev, .evidence-next', function () {
    var category = $(this).closest('tr').data('category');
    step(category, $(this).hasClass('evidence-next') ? 1 : -1);
  });

  $('.evidence-summary').on('change', '.evidence-toggle', function () {
    setHidden($(this).closest('tr').data('category'), !this.checked);
  });

  $('#evidenceList').on('click', 'li', function () {
    select(evidenceData[$(this).data('evidence')]);
  });

  $('#evidenceTextView').on('click', '.evidence-item', function (event) {
    event.stopPropagation();
    select(evidenceData[$(this).data('evidence')]);
  });

  $('#evidenceTextView').on('contextmenu', '.evidence-item', function (event) {
    event.preventDefault();
    event.stopPropagation();
    menuTarget = evidenceData[$(this).data('evidence')];
    $menu.css({top: event.pageY, left: event.pageX}).show();
  });

  $menu.on('click', 'li', function () {
    var entry = menuTarget;
    $menu.hide();
    if (!entry) {
      return;
    }
    switch ($(this).data('action')) {
      case 'copy':
        copyText(entry.text);
        break;
      case 'prev':
        select(entry);
        step(entry.category, -1);
        break;
      case 'next':
        select(entry);
        step(entry.category, 1);
        break;
      case 'hide':
        setHidden(entry.category, true);
        break;
      case 'open':
        window.location.href = entry.link;
        break;
    }
  });

  $(document).on('click', function () {
    $menu.hide();
  });

  $(document).on('keydown', function (event) {
    if (event.key === 'Escape') {
      $menu.hide();
      return;
    }
    if ($(event.target).is('input, textarea, select') || !selectedCategory) {
      return;
    }
    if (event.key === 'n') {
      step(selectedCategory, 1);
    } else if (event.key === 'p') {
      step(selectedCategory, -1);
    }
  });

  $('.evidence-summary tr[data-category]').each(function () {
    labels[$(this).data('category')] = $(this).find('td:eq(1)').text().trim();
  });
  renderList();
  var match = /^#evidence-(\d+)$/.exec(window.location.hash);
  if (match && evidenceData[match[1]]) {
    select(evidenceData[match[1]]);
  }
});
