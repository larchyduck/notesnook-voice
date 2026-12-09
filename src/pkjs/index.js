// Companion JS : tourne dans l'app Pebble du téléphone.
// Reçoit le texte dicté, le met dans une file d'attente locale, puis le poste
// dans l'Inbox API de Notesnook. Une note qui échoue reste dans la file et
// repart au prochain lancement (ou dès que la clé API est enregistrée).

var API_URL = 'https://inbox.notesnook.com/';
var QUEUE_KEY = 'pendingNotes';

// Codes renvoyés à la montre (clé STATUS)
var STATUS_ERROR_HTTP = 0;
var STATUS_OK = 1;
var STATUS_NO_KEY = 2;
var STATUS_NETWORK = 3;
var STATUS_REJECTED = 4;

// ---- Stockage ----

function getApiKey() {
  try {
    return localStorage.getItem('apiKey') || '';
  } catch (e) {
    return '';
  }
}

function loadQueue() {
  try {
    var q = JSON.parse(localStorage.getItem(QUEUE_KEY) || '[]');
    return Array.isArray(q) ? q : [];
  } catch (e) {
    return [];
  }
}

function saveQueue(q) {
  try {
    localStorage.setItem(QUEUE_KEY, JSON.stringify(q));
  } catch (e) {
    console.log('Impossible de sauvegarder la file : ' + e);
  }
}

// ---- Utilitaires ----

function sendStatus(code, pending) {
  Pebble.sendAppMessage({ STATUS: code, PENDING: pending }, null, function () {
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

function statusFor(result) {
  switch (result) {
    case 'ok': return STATUS_OK;
    case 'nokey': return STATUS_NO_KEY;
    case 'network': return STATUS_NETWORK;
    case 'rejected': return STATUS_REJECTED;
    default: return STATUS_ERROR_HTTP;
  }
}

// ---- Envoi d'une note ----
// Résultats : 'ok', 'nokey', 'network', 'auth', 'server', 'rejected'
// 'rejected' = Notesnook refuse définitivement cette note (400/413/422) :
// elle est abandonnée pour ne pas bloquer la file.

function sendOne(item, callback) {
  var key = getApiKey();
  if (!key) {
    callback('nokey');
    return;
  }

  var payload = {
    title: 'Note vocale Pebble, ' + item.ts,
    type: 'note',
    source: 'pebble',
    version: 1,
    content: {
      type: 'html',
      data: '<p>' + escapeHtml(item.text) + '</p>'
    }
  };

  var done = false;
  function finish(result) {
    if (done) {
      return;
    }
    done = true;
    callback(result);
  }

  var xhr = new XMLHttpRequest();
  xhr.open('POST', API_URL, true);
  xhr.timeout = 15000;
  xhr.setRequestHeader('Content-Type', 'application/json');
  xhr.setRequestHeader('Authorization', key);
  xhr.onload = function () {
    var s = xhr.status;
    if (s >= 200 && s < 300) {
      finish('ok');
    } else if (s === 400 || s === 413 || s === 422) {
      console.log('Notesnook refuse la note (' + s + ') : ' + xhr.responseText);
      finish('rejected');
    } else {
      console.log('Notesnook a répondu ' + s + ' : ' + xhr.responseText);
      finish(s === 401 || s === 403 ? 'auth' : 'server');
    }
  };
  xhr.onerror = function () {
    finish('network');
  };
  xhr.ontimeout = function () {
    finish('network');
  };
  xhr.send(JSON.stringify(payload));
}

// ---- File d'attente ----
// Un seul envoi à la fois, dans l'ordre. Les appelants qui arrivent pendant
// un envoi sont mis en attente et reçoivent le résultat final.

var flushing = false;
var waiters = [];

function flush(callback) {
  if (callback) {
    waiters.push(callback);
  }
  if (flushing) {
    return;
  }
  flushing = true;
  var lastResult = 'ok';

  function finish() {
    flushing = false;
    var pending = loadQueue().length;
    var cbs = waiters;
    waiters = [];
    for (var i = 0; i < cbs.length; i++) {
      cbs[i](lastResult, pending);
    }
  }

  function next() {
    var queue = loadQueue();
    if (queue.length === 0) {
      finish();
      return;
    }
    sendOne(queue[0], function (result) {
      lastResult = result;
      if (result === 'ok' || result === 'rejected') {
        // On relit la file : une note a pu être ajoutée pendant l'envoi.
        var q = loadQueue();
        q.shift();
        saveQueue(q);
        next();
      } else {
        finish();
      }
    });
  }

  next();
}

// ---- Événements Pebble ----

Pebble.addEventListener('ready', function () {
  console.log('PKJS prêt');
  flush(null); // renvoie les notes restées en attente
});

Pebble.addEventListener('appmessage', function (e) {
  var text = e.payload.NOTE_TEXT;
  if (!text) {
    return;
  }
  // On sauvegarde d'abord, on envoie ensuite : aucune note n'est perdue.
  var queue = loadQueue();
  queue.push({ text: text, ts: timestamp() });
  saveQueue(queue);
  flush(function (result, pending) {
    sendStatus(statusFor(result), pending);
  });
});

// ---- Page de réglages (clé API) ----
// Page embarquée en data: URI, donc rien à héberger.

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
      flush(null); // envoie tout de suite les notes gardées faute de clé
    }
  } catch (err) {
    console.log('Réglages illisibles : ' + err);
  }
});
