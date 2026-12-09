#include <pebble.h>

#define DICTATION_BUFFER_SIZE 1024
#define OUTBOX_SIZE 1200
#define TEXT_MAX_HEIGHT 2000

// Codes renvoyés par le JS (clé STATUS)
#define STATUS_ERROR_HTTP 0
#define STATUS_OK 1
#define STATUS_NO_KEY 2
#define STATUS_NETWORK 3
#define STATUS_REJECTED 4

static Window *s_window;
static BitmapLayer *s_logo_layer;
static GBitmap *s_logo_bitmap;
static TextLayer *s_title_layer;
static ScrollLayer *s_scroll_layer;
static TextLayer *s_text_layer;
static DictationSession *s_dictation;
static bool s_first_appear = true;
static bool s_can_resend = false;
static char s_last_note[DICTATION_BUFFER_SIZE];
static char s_status[DICTATION_BUFFER_SIZE + 160];

// ---- Affichage (texte défilant avec UP/DOWN) ----

static void show(const char *header, const char *body) {
  if (body && body[0]) {
    snprintf(s_status, sizeof(s_status), "%s\n\n%s", header, body);
  } else {
    snprintf(s_status, sizeof(s_status), "%s", header);
  }
  text_layer_set_text(s_text_layer, s_status);

  GRect bounds = layer_get_bounds(scroll_layer_get_layer(s_scroll_layer));
  text_layer_set_size(s_text_layer, GSize(bounds.size.w - 12, TEXT_MAX_HEIGHT));
  GSize content = text_layer_get_content_size(s_text_layer);
  content.h += 8;
  text_layer_set_size(s_text_layer, GSize(bounds.size.w - 12, content.h));
  scroll_layer_set_content_size(s_scroll_layer, GSize(bounds.size.w, content.h));
  scroll_layer_set_content_offset(s_scroll_layer, GPointZero, false);
}

static void start_dictation(void) {
  if (!s_dictation) {
    show("Dictée indisponible sur cette montre.", NULL);
    return;
  }
  dictation_session_start(s_dictation);
}

// ---- Envoi vers le téléphone (PebbleKit JS) ----

static void fail_to_send(void) {
  s_can_resend = true;
  show("Le téléphone ne répond pas.\nSELECT : renvoyer la note", s_last_note);
}

static void send_note(const char *text) {
  DictionaryIterator *iter;
  AppMessageResult res = app_message_outbox_begin(&iter);
  if (res != APP_MSG_OK) {
    fail_to_send();
    return;
  }
  dict_write_cstring(iter, MESSAGE_KEY_NOTE_TEXT, text);
  dict_write_end(iter);
  res = app_message_outbox_send();
  if (res != APP_MSG_OK) {
    fail_to_send();
  }
}

static void inbox_received(DictionaryIterator *iter, void *context) {
  Tuple *status = dict_find(iter, MESSAGE_KEY_STATUS);
  if (!status) {
    return;
  }
  Tuple *pending_tuple = dict_find(iter, MESSAGE_KEY_PENDING);
  int pending = pending_tuple ? (int)pending_tuple->value->int32 : 0;
  char msg[160];

  s_can_resend = false;
  switch (status->value->int32) {
    case STATUS_OK:
      vibes_short_pulse();
      show("Envoyé dans Notesnook !\nSELECT : nouvelle note", NULL);
      break;
    case STATUS_NO_KEY:
      vibes_double_pulse();
      snprintf(msg, sizeof(msg),
               "Clé API manquante. Note gardée (%d en attente).\nConfigure l'app dans l'app Pebble.",
               pending);
      show(msg, NULL);
      break;
    case STATUS_NETWORK:
      vibes_double_pulse();
      snprintf(msg, sizeof(msg),
               "Pas de réseau. Note gardée (%d en attente), renvoi au prochain lancement.",
               pending);
      show(msg, NULL);
      break;
    case STATUS_REJECTED:
      vibes_double_pulse();
      show("Notesnook a refusé cette note. Elle est abandonnée.\nSELECT : nouvelle note", NULL);
      break;
    default:
      vibes_double_pulse();
      snprintf(msg, sizeof(msg),
               "Notesnook a refusé la requête (clé API ?). Note gardée (%d en attente).",
               pending);
      show(msg, NULL);
      break;
  }
}

static void outbox_failed(DictionaryIterator *iter, AppMessageResult reason, void *context) {
  fail_to_send();
}

// ---- Dictée ----

static void dictation_callback(DictationSession *session, DictationSessionStatus status,
                               char *transcription, void *context) {
  if (status == DictationSessionStatusSuccess && transcription) {
    strncpy(s_last_note, transcription, sizeof(s_last_note) - 1);
    s_last_note[sizeof(s_last_note) - 1] = '\0';
    s_can_resend = false;
    show("Envoi en cours...", s_last_note);
    send_note(s_last_note);
  } else {
    show("Dictée annulée ou en erreur.\nSELECT : réessayer", NULL);
  }
}

// ---- Boutons (UP/DOWN gérés par le ScrollLayer) ----

static void select_click_handler(ClickRecognizerRef recognizer, void *context) {
  if (s_can_resend) {
    s_can_resend = false;
    show("Envoi en cours...", s_last_note);
    send_note(s_last_note);
  } else {
    start_dictation();
  }
}

static void scroll_click_config(void *context) {
  window_single_click_subscribe(BUTTON_ID_SELECT, select_click_handler);
}

// ---- Fenêtre ----

static void window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(root);

  s_logo_bitmap = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_LOGO);
  s_logo_layer = bitmap_layer_create(GRect(6, 5, 25, 25));
  bitmap_layer_set_bitmap(s_logo_layer, s_logo_bitmap);
  bitmap_layer_set_compositing_mode(s_logo_layer, GCompOpSet);
  layer_add_child(root, bitmap_layer_get_layer(s_logo_layer));

  s_title_layer = text_layer_create(GRect(36, 4, bounds.size.w - 42, 30));
  text_layer_set_font(s_title_layer, fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD));
  text_layer_set_text(s_title_layer, "Notesnook Voice");
  layer_add_child(root, text_layer_get_layer(s_title_layer));

  s_scroll_layer = scroll_layer_create(GRect(0, 38, bounds.size.w, bounds.size.h - 38));
  scroll_layer_set_callbacks(s_scroll_layer, (ScrollLayerCallbacks){
    .click_config_provider = scroll_click_config,
  });
  scroll_layer_set_click_config_onto_window(s_scroll_layer, window);
  layer_add_child(root, scroll_layer_get_layer(s_scroll_layer));

  s_text_layer = text_layer_create(GRect(6, 0, bounds.size.w - 12, TEXT_MAX_HEIGHT));
  text_layer_set_font(s_text_layer, fonts_get_system_font(FONT_KEY_GOTHIC_18));
  text_layer_set_overflow_mode(s_text_layer, GTextOverflowModeWordWrap);
  scroll_layer_add_child(s_scroll_layer, text_layer_get_layer(s_text_layer));

  show("Dictée en cours...\nSELECT : recommencer", NULL);
}

static void window_appear(Window *window) {
  if (s_first_appear) {
    s_first_appear = false;
    start_dictation();
  }
}

static void window_unload(Window *window) {
  text_layer_destroy(s_text_layer);
  scroll_layer_destroy(s_scroll_layer);
  text_layer_destroy(s_title_layer);
  bitmap_layer_destroy(s_logo_layer);
  gbitmap_destroy(s_logo_bitmap);
}

static void init(void) {
  s_dictation = dictation_session_create(DICTATION_BUFFER_SIZE, dictation_callback, NULL);

  app_message_register_inbox_received(inbox_received);
  app_message_register_outbox_failed(outbox_failed);
  app_message_open(64, OUTBOX_SIZE);

  s_window = window_create();
  window_set_window_handlers(s_window, (WindowHandlers){
    .load = window_load,
    .appear = window_appear,
    .unload = window_unload,
  });
  window_stack_push(s_window, true);
}

static void deinit(void) {
  if (s_dictation) {
    dictation_session_destroy(s_dictation);
  }
  window_destroy(s_window);
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
