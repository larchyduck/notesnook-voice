var API_URL = 'https://inbox.notesnook.com/';

var STATUS_ERROR_HTTP = 0;
var STATUS_OK = 1;
var STATUS_NO_KEY = 2;
var STATUS_NETWORK = 3;

function getApiKey() {
  try {
    return localStorage.getItem('apiKey') || '';
  } catch (e) {
    return '';
  }
}

function sendStatus(code) {
  Pebble.sendAppMessage({ STATUS: code }, null, function () {
    console.log('Échec de l\'envoi du statut vers la montre');
  });
}

function escapeHtml(s) {
  return s.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;');
}

function pad(n) {
  return (n < 10 ? '0' : '') + n;
}

function timestamp() {
  var d = new Date();
  return d.getFullYear() + '-' + pad(d.getMonth() + 1) + '-' + pad(d.getDate()) +
    ' ' + pad(d.getHours()) + ':' + pad(d.getMinutes());
}

function makeTitle(text) {
  var t = text.replace(/\s+/g, ' ').replace(/^\s+|\s+$/g, '');
  if (t.length > 50) {
    t = t.substring(0, 47) + '...';
  }
  return t || 'Note vocale';
}

function postNote(text) {
  var key = getApiKey();
  if (!key) {
    sendStatus(STATUS_NO_KEY);
    return;
  }

  var payload = {
    title: makeTitle(text),
    type: 'note',
    source: 'pebble',
    version: 1,
    content: {
      type: 'html',
      data: '<p>' + escapeHtml(text) + '</p><p><em>Note vocale Pebble, ' + timestamp() + '</em></p>'
    }
  };

  var xhr = new XMLHttpRequest();
  xhr.open('POST', API_URL, true);
  xhr.timeout = 15000;
  xhr.setRequestHeader('Content-Type', 'application/json');
  xhr.setRequestHeader('Authorization', key);
  xhr.onload = function () {
    if (xhr.status >= 200 && xhr.status < 300) {
      sendStatus(STATUS_OK);
    } else {
      console.log('Notesnook a répondu ' + xhr.status + ' : ' + xhr.responseText);
      sendStatus(STATUS_ERROR_HTTP);
    }
  };
  xhr.onerror = function () {
    sendStatus(STATUS_NETWORK);
  };
  xhr.ontimeout = function () {
    sendStatus(STATUS_NETWORK);
  };
  xhr.send(JSON.stringify(payload));
}

Pebble.addEventListener('ready', function () {
  console.log('PKJS prêt');
});

Pebble.addEventListener('appmessage', function (e) {
  var text = e.payload.NOTE_TEXT;
  if (text) {
    postNote(text);
  }
});

function configPage(hasKey) {
  var status = hasKey ? 'Une clé est déjà enregistrée. Laisse vide pour la conserver.' : 'Aucune clé enregistrée.';
  var script =
    "var m = location.href.match(/[?&]return_to=([^&#]+)/);" +
    "var rt = m ? decodeURIComponent(m[1]) : 'pebblejs://close#';" +
    "document.getElementById('s').onclick = function () {" +
    "  var cfg = { apiKey: document.getElementById('k').value.replace(/^\\s+|\\s+$/g, '') };" +
    "  location.href = rt + encodeURIComponent(JSON.stringify(cfg));" +
    "};";
  return '<!DOCTYPE html><html><head><meta charset="utf-8">' +
    '<meta name="viewport" content="width=device-width, initial-scale=1">' +
    '<title>Notesnook Voice</title>' +
    '<style>body{font-family:sans-serif;margin:16px}input,button{width:100%;font-size:16px;padding:10px;margin-top:8px;box-sizing:border-box}</style>' +
    '</head><body><h2>Notesnook Voice</h2>' +
    '<p>Clé API de l\'Inbox Notesnook</p>' +
    '<input id="k" type="password" placeholder="nn__...">' +
    '<p>' + status + '</p>' +
    '<button id="s">Enregistrer</button>' +
    '<script>' + script + '</script></body></html>';
}

Pebble.addEventListener('showConfiguration', function () {
  var url = 'data:text/html;charset=utf-8,' + encodeURIComponent(configPage(!!getApiKey()));
  Pebble.openURL(url);
});

Pebble.addEventListener('webviewclosed', function (e) {
  if (!e || !e.response) {
    return;
  }
  try {
    var cfg = JSON.parse(decodeURIComponent(e.response));
    if (cfg.apiKey) {
      localStorage.setItem('apiKey', cfg.apiKey);
      console.log('Clé API enregistrée');
    }
  } catch (err) {
    console.log('Réglages illisibles : ' + err);
  }
});
