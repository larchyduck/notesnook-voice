#include <pebble.h>

#define DICTATION_BUFFER_SIZE 512
#define OUTBOX_SIZE 640

#define STATUS_ERROR_HTTP 0
#define STATUS_OK 1
#define STATUS_NO_KEY 2
#define STATUS_NETWORK 3

static Window *s_window;
static TextLayer *s_title_layer;
static TextLayer *s_text_layer;
static DictationSession *s_dictation;
static bool s_first_appear = true;
static char s_status[DICTATION_BUFFER_SIZE + 48];

static void show(const char *header, const char *body) {
  if (body && body[0]) {
    snprintf(s_status, sizeof(s_status), "%s\n\n%s", header, body);
  } else {
    snprintf(s_status, sizeof(s_status), "%s", header);
  }
  text_layer_set_text(s_text_layer, s_status);
}

static void start_dictation(void) {
  if (!s_dictation) {
    show("Dictée indisponible sur cette montre.", NULL);
    return;
  }
  dictation_session_start(s_dictation);
}

static void send_note(const char *text) {
  DictionaryIterator *iter;
  AppMessageResult res = app_message_outbox_begin(&iter);
  if (res != APP_MSG_OK) {
    show("Erreur d'envoi vers le téléphone.\nSELECT : réessayer", NULL);
    return;
  }
  dict_write_cstring(iter, MESSAGE_KEY_NOTE_TEXT, text);
  dict_write_end(iter);
  res = app_message_outbox_send();
  if (res != APP_MSG_OK) {
    show("Erreur d'envoi vers le téléphone.\nSELECT : réessayer", NULL);
  }
}

static void inbox_received(DictionaryIterator *iter, void *context) {
  Tuple *t = dict_find(iter, MESSAGE_KEY_STATUS);
  if (!t) {
    return;
  }
  switch (t->value->int32) {
    case STATUS_OK:
      vibes_short_pulse();
      show("Envoyé dans Notesnook !\nSELECT : nouvelle note", NULL);
      break;
    case STATUS_NO_KEY:
      vibes_double_pulse();
      show("Clé API manquante.\nConfigure l'app dans l'app Pebble (réglages).", NULL);
      break;
    case STATUS_NETWORK:
      vibes_double_pulse();
      show("Pas de réseau côté téléphone.\nSELECT : nouvelle note", NULL);
      break;
    default:
      vibes_double_pulse();
      show("Notesnook a refusé la note (vérifie la clé API).", NULL);
      break;
  }
}

static void outbox_failed(DictionaryIterator *iter, AppMessageResult reason, void *context) {
  show("Le téléphone ne répond pas.\nSELECT : réessayer", NULL);
}

static void dictation_callback(DictationSession *session, DictationSessionStatus status,
                               char *transcription, void *context) {
  if (status == DictationSessionStatusSuccess) {
    show("Envoi en cours...", transcription);
    send_note(transcription);
  } else {
    show("Dictée annulée ou en erreur.\nSELECT : réessayer", NULL);
  }
}

static void select_click_handler(ClickRecognizerRef recognizer, void *context) {
  start_dictation();
}

static void click_config_provider(void *context) {
  window_single_click_subscribe(BUTTON_ID_SELECT, select_click_handler);
}

static void window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(root);

  s_title_layer = text_layer_create(GRect(6, 4, bounds.size.w - 12, 30));
  text_layer_set_font(s_title_layer, fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD));
  text_layer_set_text(s_title_layer, "Notesnook Voice");
  layer_add_child(root, text_layer_get_layer(s_title_layer));

  s_text_layer = text_layer_create(GRect(6, 38, bounds.size.w - 12, bounds.size.h - 42));
  text_layer_set_font(s_text_layer, fonts_get_system_font(FONT_KEY_GOTHIC_18));
  text_layer_set_overflow_mode(s_text_layer, GTextOverflowModeTrailingEllipsis);
  layer_add_child(root, text_layer_get_layer(s_text_layer));

  show("Dictée en cours...\nSELECT : recommencer", NULL);
}

static void window_appear(Window *window) {
  if (s_first_appear) {
    s_first_appear = false;
    start_dictation();
  }
}

static void window_unload(Window *window) {
  text_layer_destroy(s_title_layer);
  text_layer_destroy(s_text_layer);
}

static void init(void) {
  s_dictation = dictation_session_create(DICTATION_BUFFER_SIZE, dictation_callback, NULL);

  app_message_register_inbox_received(inbox_received);
  app_message_register_outbox_failed(outbox_failed);
  app_message_open(64, OUTBOX_SIZE);

  s_window = window_create();
  window_set_click_config_provider(s_window, click_config_provider);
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
