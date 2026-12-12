#include <pebble.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bible_meta.h"
#include "message_keys.auto.h"

#define BIBBLE_STATUS_LENGTH 160
#define BIBBLE_READER_TEXT_LENGTH 2048
#define BIBBLE_PAYLOAD_LENGTH 2200
#define BIBBLE_DICTATION_LENGTH 128
#define BIBBLE_REF_LENGTH 80
#define BIBBLE_SEARCH_EXCERPT_LENGTH 68
#define BIBBLE_SEARCH_OUTBOX_PAYLOAD_LENGTH 160
#define BIBBLE_SEARCH_PAGE_SIZE 5
#define BIBBLE_SEARCH_ROW_HEIGHT 40
#define BIBBLE_GRID_COLUMNS 3
// Books can be chosen from a testament menu and then a one-per-row list
// instead of the three-column grid. A setting; on by default on the Pebble 2
// Duo (flint), whose small screen suits the list best.
#if defined(PBL_PLATFORM_FLINT)
#define BIBBLE_TESTAMENT_MENU_DEFAULT true
#else
#define BIBBLE_TESTAMENT_MENU_DEFAULT false
#endif
#define BIBBLE_OLD_TESTAMENT_BOOKS 39
#define BIBBLE_GRID_CELL_HEIGHT 38
// Five complete grid rows fit between the stacked round header and the lower curve.
#define BIBBLE_ROUND_GRID_SIDE_INSET 30
#define BIBBLE_ROUND_GRID_BOTTOM_GAP 32
#define BIBBLE_ROUND_SEARCH_SIDE_INSET 40
#define BIBBLE_ROUND_SEARCH_VISIBLE_ROWS 4
#define BIBBLE_TOUCH_TAP_MAX_PX 15
#define BIBBLE_TOUCH_SWIPE_MIN_PX 40
#define BIBBLE_HEADER_HEIGHT_14 18
#define BIBBLE_HEADER_HEIGHT_18 22
#define BIBBLE_HEADER_HEIGHT_24 28
#define BIBBLE_HEADER_HEIGHT_28 32
#define BIBBLE_HEADER_TIME_WIDTH_14 42
#define BIBBLE_HEADER_TIME_WIDTH_18 52
#define BIBBLE_HEADER_TIME_WIDTH_24 68
#define BIBBLE_HEADER_TIME_WIDTH_28 80
#define BIBBLE_READER_TEXT_PADDING 4
#define BIBBLE_READER_TEXT_MEASURE_HEIGHT 24000
#define BIBBLE_ROUND_HEADER_HEIGHT 38
#define BIBBLE_ROUND_HEADER_LINE_HEIGHT 18
#define BIBBLE_ROUND_HEADER_LABEL_Y 18
#define BIBBLE_ROUND_TEXT_FLOW_INSET 4
#define BIBBLE_PAGE_CACHE_SIZE 8
#define BIBBLE_PREFETCH_STEP_COUNT 6
#define BIBBLE_OUTBOX_QUEUE_SIZE 8
#define BIBBLE_OUTBOX_TYPE_LENGTH 24
#define BIBBLE_OUTBOX_RETRY_MS 50
#define BIBBLE_PAGE_RESPONSE_TIMEOUT_MS 30000
#define BIBBLE_READY_DELAY_MS 300
#define BIBBLE_PAGE_REQUEST_DELAY_MS 120
#define BIBBLE_SELECT_HOLD_MS 700
#define BIBBLE_PERSIST_LEGACY_LARGE_TEXT 1
#define BIBBLE_PERSIST_FONT_SIZE 2
#define BIBBLE_PERSIST_FONT_BOLD 3
#define BIBBLE_PERSIST_DARK_THEME 4
#define BIBBLE_PERSIST_MS_PER_CHAR 5
#define BIBBLE_PERSIST_SMOOTH_SCROLL 6
#define BIBBLE_PERSIST_TESTAMENT_MENU 7
#define BIBBLE_MSG_SET_SETTINGS "set_settings"
// Two-button chord (up+down) opens settings when the second press lands
// within this long of the first.
#define BIBBLE_CHORD_WINDOW_MS 1500
#define BIBBLE_DOUBLE_CLICK_MS 400
// Auto-scroll pacing: learned reading speed in ms per character of page text.
#define BIBBLE_DEFAULT_MS_PER_CHAR 55
#define BIBBLE_MIN_MS_PER_CHAR 15
#define BIBBLE_MAX_MS_PER_CHAR 400
#define BIBBLE_AUTOSCROLL_MIN_MS 3000
#define BIBBLE_AUTOSCROLL_MAX_MS 120000
#define BIBBLE_AUTOSCROLL_TICK_MS 500
#define BIBBLE_SMOOTH_MIN_STEP_MS 30

#define BIBBLE_MSG_READY "ready"
#define BIBBLE_MSG_PAGE_REQUEST "page_request"
#define BIBBLE_MSG_PREFETCH_REQUEST "prefetch_request"
#define BIBBLE_MSG_DICTATION_LOOKUP "dictation_lookup"
#define BIBBLE_MSG_SEARCH_PAGE_REQUEST "search_page_request"
#define BIBBLE_MSG_STATUS "status"
#define BIBBLE_MSG_PAGE "page"
#define BIBBLE_MSG_PREFETCH_PAGE "prefetch_page"
#define BIBBLE_MSG_SEARCH_RESULTS "search_results"
#define BIBBLE_MSG_SETTINGS "settings"
#define BIBBLE_MSG_NAVIGATE "navigate"
#define BIBBLE_MSG_ERROR "error"

static Window *s_book_window;
static bool s_testament_menu = BIBBLE_TESTAMENT_MENU_DEFAULT;
static Window *s_testament_window;
static MenuLayer *s_testament_menu_layer;
static StatusBarLayer *s_testament_status_bar;
static uint8_t s_book_range_start = 0;
static uint8_t s_book_range_count = BIBBLE_BOOK_COUNT;
static Window *s_chapter_window;
static Window *s_verse_window;
static Window *s_reader_window;
static Window *s_search_window;
static ScrollLayer *s_book_scroll_layer;
static ScrollLayer *s_chapter_scroll_layer;
static ScrollLayer *s_verse_scroll_layer;
static ScrollLayer *s_reader_scroll_layer;
static ScrollLayer *s_search_scroll_layer;
static Layer *s_book_grid_layer;
static Layer *s_chapter_grid_layer;
static Layer *s_verse_grid_layer;
static Layer *s_search_list_layer;
static Layer *s_book_header_layer;
static Layer *s_chapter_header_layer;
static Layer *s_verse_header_layer;
static Layer *s_reader_header_layer;
static Layer *s_search_header_layer;
static TextLayer *s_book_status_layer;
static TextLayer *s_chapter_status_layer;
static TextLayer *s_verse_status_layer;
static TextLayer *s_book_time_layer;
static TextLayer *s_chapter_time_layer;
static TextLayer *s_verse_time_layer;
static Layer *s_reader_body_layer;
static TextLayer *s_reader_reference_layer;
static TextLayer *s_reader_time_layer;
static TextLayer *s_search_status_layer;
static TextLayer *s_search_time_layer;
static AppTimer *s_ready_timer;
static AppTimer *s_page_request_timer;
static AppTimer *s_select_hold_timer;
static AppTimer *s_outbox_retry_timer;
static AppTimer *s_page_response_timer;
#if defined(PBL_MICROPHONE)
static DictationSession *s_dictation_session;
#endif

static char s_status[BIBBLE_STATUS_LENGTH] = "Select a book";
static char s_chapter_status[BIBBLE_STATUS_LENGTH] = "";
static char s_verse_status[BIBBLE_STATUS_LENGTH] = "";
static char s_reader_text[BIBBLE_READER_TEXT_LENGTH] = "";
// Scratch space for parsing inbound payloads. Kept off the stack: a 2 KB
// local in the inbox handlers overflows the smaller app stack on flint.
static char s_payload_buffer[BIBBLE_PAYLOAD_LENGTH];
static char s_current_reference[BIBBLE_REF_LENGTH] = "";
static char s_reader_reference[BIBBLE_REF_LENGTH] = "";
static char s_search_query[BIBBLE_DICTATION_LENGTH] = "";
static char s_header_time[8] = "";
static uint8_t s_selected_book;
static uint8_t s_selected_chapter = 1;
static uint16_t s_selected_chapter_index;
static uint16_t s_selected_verse_index;
static uint8_t s_current_book;
static uint8_t s_current_chapter = 1;
static uint8_t s_current_verse = 1;
static uint16_t s_current_page = 1;
static uint16_t s_page_count = 1;
static uint8_t s_pending_page_book;
static uint8_t s_pending_page_chapter;
static uint8_t s_pending_page_verse;
static uint16_t s_pending_page;
static uint16_t s_page_request_generation;
static bool s_reader_loading;
static uint8_t s_font_size = 18;
static bool s_bold_text = true;
static bool s_select_hold_fired;
static bool s_touch_subscribed;
static bool s_touch_down;
static bool s_touch_dragged;
static int s_touch_down_x;
static int s_touch_down_y;
static int s_touch_last_y;
static uint16_t s_search_generation;
static uint16_t s_search_page_offset;
static uint16_t s_search_total;
static uint16_t s_search_pending_selection;
static uint8_t s_search_hit_count;
static uint8_t s_search_selected_index;
static bool s_search_loading;

typedef struct {
  bool valid;
  uint8_t book;
  uint8_t chapter;
  uint8_t verse;
  uint16_t page;
  uint16_t page_count;
  uint32_t last_used;
  char text[BIBBLE_READER_TEXT_LENGTH];
} BibbleCachedPage;

typedef struct {
  uint8_t book;
  uint8_t chapter;
  uint16_t page;
  uint16_t page_count;
} BibblePageCursor;

typedef struct {
  bool valid;
  uint8_t book;
  uint8_t chapter;
  uint8_t verse;
  char excerpt[BIBBLE_SEARCH_EXCERPT_LENGTH];
} BibbleSearchHit;

typedef struct {
  bool report_error;
  bool prefetch;
  char type[BIBBLE_OUTBOX_TYPE_LENGTH];
  char payload[BIBBLE_SEARCH_OUTBOX_PAYLOAD_LENGTH];
} BibbleOutgoingMessage;

static BibbleCachedPage s_page_cache[BIBBLE_PAGE_CACHE_SIZE];
static uint32_t s_page_cache_clock;
static uint16_t s_prefetch_generation;
static uint8_t s_prefetch_step;
static int8_t s_prefetch_direction;
static bool s_prefetch_in_flight;
static BibblePageCursor s_prefetch_forward_cursor;
static BibblePageCursor s_prefetch_backward_cursor;
static BibbleSearchHit s_search_hits[BIBBLE_SEARCH_PAGE_SIZE];
static BibbleOutgoingMessage s_outbox_queue[BIBBLE_OUTBOX_QUEUE_SIZE];
static uint8_t s_outbox_count;
static bool s_outbox_busy;
// Interleave the nearest pages in both directions, then spend the larger window on look-ahead.
static const int8_t BIBBLE_PREFETCH_DIRECTIONS[BIBBLE_PREFETCH_STEP_COUNT] = {1, -1, 1, -1, 1, 1};

typedef enum {
  BibbleGridKindNone = 0,
  BibbleGridKindBook,
  BibbleGridKindChapter,
  BibbleGridKindVerse,
} BibbleGridKind;

static void prv_set_status(const char *status);
static void prv_update_status_layers(void);
static void prv_update_active_status_layer(void);
static void prv_update_reader_layers(bool reset_scroll);
static void prv_start_prefetch(void);
static bool prv_send_message(const char *type, const char *payload);
static void prv_flush_outbox_queue(void);
static void prv_request_page(uint8_t book, uint8_t chapter, uint8_t verse, uint16_t page);
static void prv_schedule_page_request(uint8_t book, uint8_t chapter, uint8_t verse, uint16_t page);
static void prv_show_chapter_window(uint8_t book, uint8_t chapter);
static void prv_show_verse_window(uint8_t book, uint8_t chapter, uint8_t verse);
static void prv_show_reader_window(uint8_t book, uint8_t chapter, uint8_t verse, bool request_page);
static void prv_show_search_window(void);
static void prv_start_dictation(void);
static BibbleGridKind prv_active_grid(void);
static void prv_touch_handler(const TouchEvent *event, void *context);
static void prv_testament_touch_tap(int x, int y);
static void prv_grid_click_config_provider(void *context);
static void prv_reader_click_config_provider(void *context);
static void prv_search_click_config_provider(void *context);
static void prv_minute_tick_handler(struct tm *tick_time, TimeUnits units_changed);
static void prv_select_raw_down_handler(ClickRecognizerRef recognizer, void *context);
static void prv_select_raw_up_handler(ClickRecognizerRef recognizer, void *context);

static bool s_dark_theme;

static GColor prv_fg(void) {
  return s_dark_theme ? GColorWhite : GColorBlack;
}

static GColor prv_bg(void) {
  return s_dark_theme ? GColorBlack : GColorWhite;
}

static uint32_t prv_now_ms(void) {
  time_t seconds;
  uint16_t millis;

  time_ms(&seconds, &millis);
  return (uint32_t)seconds * 1000 + millis;
}

// time_ms() can step backwards by up to a second; treat that as no time.
static uint32_t prv_elapsed_ms(uint32_t since) {
  uint32_t now = prv_now_ms();
  return (int32_t)(now - since) > 0 ? now - since : 0;
}

static void prv_show_settings_window(void);
static void prv_chord_raw_down(ClickRecognizerRef recognizer, void *context);
static void prv_chord_raw_up(ClickRecognizerRef recognizer, void *context);
static void prv_autoscroll_schedule(void);
static void prv_autoscroll_stop(bool notify);

static bool s_autoscroll;
static uint32_t s_autoscroll_start_ms;
static uint32_t s_autoscroll_duration_ms;
// Smooth mode scrolls the page up a pixel at a time, drawing the prefetched
// next page beneath it, and swaps pages once the current one has scrolled off.
static bool s_smooth_scroll;
static int16_t s_scroll_offset;
static bool s_chord_swallow;
static bool s_reader_reload_pending;

static int16_t prv_grid_cell_height(void) {
  return BIBBLE_GRID_CELL_HEIGHT;
}

static int16_t prv_header_height(void) {
#if defined(PBL_ROUND)
  return BIBBLE_ROUND_HEADER_HEIGHT;
#else
  if (s_font_size == 28) {
    return BIBBLE_HEADER_HEIGHT_28;
  }
  if (s_font_size == 24) {
    return BIBBLE_HEADER_HEIGHT_24;
  }
  if (s_font_size == 18) {
    return BIBBLE_HEADER_HEIGHT_18;
  }
  return BIBBLE_HEADER_HEIGHT_14;
#endif
}

static int16_t prv_header_text_height(void) {
#if defined(PBL_ROUND)
  return BIBBLE_ROUND_HEADER_LINE_HEIGHT;
#else
  if (s_font_size == 28) {
    return BIBBLE_HEADER_HEIGHT_28;
  }
  if (s_font_size == 24) {
    return BIBBLE_HEADER_HEIGHT_24;
  }
  if (s_font_size == 18) {
    return BIBBLE_HEADER_HEIGHT_18;
  }
  return BIBBLE_HEADER_HEIGHT_14;
#endif
}

#if !defined(PBL_ROUND)
static int16_t prv_header_time_width(void) {
  if (s_font_size == 28) {
    return BIBBLE_HEADER_TIME_WIDTH_28;
  }
  if (s_font_size == 24) {
    return BIBBLE_HEADER_TIME_WIDTH_24;
  }
  if (s_font_size == 18) {
    return BIBBLE_HEADER_TIME_WIDTH_18;
  }
  return BIBBLE_HEADER_TIME_WIDTH_14;
}
#endif

static GFont prv_selected_font(void) {
  if (s_font_size == 28) {
    return fonts_get_system_font(s_bold_text ? FONT_KEY_GOTHIC_28_BOLD : FONT_KEY_GOTHIC_28);
  }
  if (s_font_size == 24) {
    return fonts_get_system_font(s_bold_text ? FONT_KEY_GOTHIC_24_BOLD : FONT_KEY_GOTHIC_24);
  }
  if (s_font_size == 18) {
    return fonts_get_system_font(s_bold_text ? FONT_KEY_GOTHIC_18_BOLD : FONT_KEY_GOTHIC_18);
  }
  return fonts_get_system_font(s_bold_text ? FONT_KEY_GOTHIC_14_BOLD : FONT_KEY_GOTHIC_14);
}

static GFont prv_header_font(void) {
#if defined(PBL_ROUND)
  // A fixed compact face leaves enough width for full references in the narrow top chord.
  return fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD);
#else
  return prv_selected_font();
#endif
}

static GFont prv_reader_font(void) {
  return prv_selected_font();
}

static GFont prv_grid_font(void) {
  return fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD);
}

static GFont prv_search_reference_font(void) {
  return fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD);
}

static GFont prv_search_excerpt_font(void) {
  return fonts_get_system_font(FONT_KEY_GOTHIC_14);
}

static GFont prv_search_hit_font(void) {
  return fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD);
}

static void prv_copy_string(char *dest, size_t dest_size, const char *src) {
  if (!dest || dest_size == 0) {
    return;
  }
  snprintf(dest, dest_size, "%s", src ? src : "");
}

static GRect prv_grid_frame_for_bounds(GRect bounds) {
#if defined(PBL_ROUND)
  return GRect(BIBBLE_ROUND_GRID_SIDE_INSET, prv_header_height(),
               bounds.size.w - (BIBBLE_ROUND_GRID_SIDE_INSET * 2),
               bounds.size.h - prv_header_height() - BIBBLE_ROUND_GRID_BOTTOM_GAP);
#else
  int16_t header_height = prv_header_height();
  return GRect(0, header_height, bounds.size.w, bounds.size.h - header_height);
#endif
}

static GRect prv_reader_body_frame_for_bounds(GRect bounds) {
#if defined(PBL_ROUND)
  return GRect(0, prv_header_height(), bounds.size.w,
               bounds.size.h - prv_header_height() - 4);
#else
  int16_t header_height = prv_header_height();
  return GRect(4, header_height + 4, bounds.size.w - 8,
               bounds.size.h - header_height - 8);
#endif
}

static GRect prv_search_frame_for_bounds(GRect bounds) {
#if defined(PBL_ROUND)
  return GRect(BIBBLE_ROUND_SEARCH_SIDE_INSET, prv_header_height(),
               bounds.size.w - (BIBBLE_ROUND_SEARCH_SIDE_INSET * 2),
               BIBBLE_ROUND_SEARCH_VISIBLE_ROWS * BIBBLE_SEARCH_ROW_HEIGHT);
#else
  return prv_grid_frame_for_bounds(bounds);
#endif
}

static void prv_copy_payload_field(char *dest, size_t dest_size, const char *src) {
  size_t index;

  if (!dest || dest_size == 0) {
    return;
  }
  if (!src) {
    dest[0] = '\0';
    return;
  }

  for (index = 0; index + 1 < dest_size && src[index]; index += 1) {
    char c = src[index];
    dest[index] = (c == '|' || c == '\n' || c == '\r') ? ' ' : c;
  }
  dest[index] = '\0';
}

static const char *prv_next_field(char **cursor) {
  char *start;
  char *separator;

  if (!cursor || !*cursor) {
    return "";
  }

  start = *cursor;
  separator = strchr(start, '|');
  if (separator) {
    *separator = '\0';
    *cursor = separator + 1;
  } else {
    *cursor = NULL;
  }

  return start;
}

static int prv_iabs(int value) {
  return value < 0 ? -value : value;
}

static uint16_t prv_chapter_offset(uint8_t book) {
  return book < BIBBLE_BOOK_COUNT ? BIBBLE_BOOK_CHAPTER_OFFSETS[book] : 0;
}

static uint8_t prv_chapter_count(uint8_t book) {
  return book < BIBBLE_BOOK_COUNT ? BIBBLE_BOOK_CHAPTER_COUNTS[book] : 0;
}

static uint8_t prv_verse_count(uint8_t book, uint8_t chapter) {
  uint16_t index;

  if (book >= BIBBLE_BOOK_COUNT || chapter < 1 || chapter > prv_chapter_count(book)) {
    return 0;
  }

  index = prv_chapter_offset(book) + chapter - 1;
  return BIBBLE_CHAPTER_VERSE_COUNTS[index];
}

static const char *const BIBBLE_BOOK_SHORT_NAMES[BIBBLE_BOOK_COUNT] = {
  "Gen", "Exo", "Lev", "Num", "Deu", "Jos", "Jdg", "Rut", "1Sa", "2Sa", "1Ki", "2Ki",
  "1Ch", "2Ch", "Ezr", "Neh", "Est", "Job", "Psa", "Pro", "Ecc", "Sng", "Isa", "Jer",
  "Lam", "Ezk", "Dan", "Hos", "Joe", "Amo", "Oba", "Jon", "Mic", "Nah", "Hab", "Zep",
  "Hag", "Zec", "Mal", "Mat", "Mrk", "Luk", "Jhn", "Act", "Rom", "1Co", "2Co", "Gal",
  "Eph", "Php", "Col", "1Th", "2Th", "1Ti", "2Ti", "Tit", "Phm", "Heb", "Jas", "1Pe",
  "2Pe", "1Jn", "2Jn", "3Jn", "Jud", "Rev"
};

static void prv_format_chapter_reference(char *dest, size_t dest_size, uint8_t book, uint8_t chapter) {
  if (book >= BIBBLE_BOOK_COUNT) {
    prv_copy_string(dest, dest_size, "");
    return;
  }
  snprintf(dest, dest_size, "%s %u", BIBBLE_BOOK_NAMES[book], chapter);
}

static void prv_header_frames_for_bounds(GRect bounds, GRect *header_frame, GRect *label_frame,
                                         GRect *time_frame) {
  int16_t header_height = prv_header_height();
  int16_t text_height = prv_header_text_height();
#if defined(PBL_ROUND)
  *header_frame = GRect(0, 0, bounds.size.w, header_height);
  *label_frame = GRect(0, BIBBLE_ROUND_HEADER_LABEL_Y, bounds.size.w, text_height);
  *time_frame = GRect(0, 0, bounds.size.w, text_height);
#else
  int16_t time_width = prv_header_time_width();
  *header_frame = GRect(0, 0, bounds.size.w, header_height);
  *label_frame = GRect(4, 0, bounds.size.w - time_width - 8, text_height);
  *time_frame = GRect(bounds.size.w - time_width - 4, 0, time_width, text_height);
#endif
}

static void prv_create_header(Layer *root, GRect bounds, Layer **header_out, TextLayer **label_out,
                              TextLayer **time_out) {
  GRect header_frame;
  GRect label_frame;
  GRect time_frame;

  prv_header_frames_for_bounds(bounds, &header_frame, &label_frame, &time_frame);

  *header_out = layer_create(header_frame);
  layer_add_child(root, *header_out);

  *label_out = text_layer_create(label_frame);
  text_layer_set_font(*label_out, prv_header_font());
  text_layer_set_overflow_mode(*label_out, GTextOverflowModeTrailingEllipsis);
  text_layer_set_background_color(*label_out, GColorClear);
  text_layer_set_text_color(*label_out, prv_fg());
#if defined(PBL_ROUND)
  text_layer_set_text_alignment(*label_out, GTextAlignmentCenter);
#endif
  layer_add_child(*header_out, text_layer_get_layer(*label_out));

  *time_out = text_layer_create(time_frame);
  text_layer_set_font(*time_out, prv_header_font());
  text_layer_set_overflow_mode(*time_out, GTextOverflowModeFill);
  text_layer_set_background_color(*time_out, GColorClear);
  text_layer_set_text_color(*time_out, prv_fg());
#if defined(PBL_ROUND)
  text_layer_set_text_alignment(*time_out, GTextAlignmentCenter);
#else
  text_layer_set_text_alignment(*time_out, GTextAlignmentRight);
#endif
  layer_add_child(*header_out, text_layer_get_layer(*time_out));

#if defined(PBL_ROUND)
  text_layer_enable_screen_text_flow_and_paging(*label_out, BIBBLE_ROUND_TEXT_FLOW_INSET);
  text_layer_enable_screen_text_flow_and_paging(*time_out, BIBBLE_ROUND_TEXT_FLOW_INSET);
#endif
}

static void prv_relayout_header(Window *window, Layer *header, TextLayer *label, TextLayer *time_layer) {
  GRect bounds;
  GRect header_frame;
  GRect label_frame;
  GRect time_frame;

  if (!window || !header || !label || !time_layer) {
    return;
  }

  bounds = layer_get_bounds(window_get_root_layer(window));
  prv_header_frames_for_bounds(bounds, &header_frame, &label_frame, &time_frame);
  layer_set_frame(header, header_frame);
  layer_set_frame(text_layer_get_layer(label), label_frame);
  layer_set_frame(text_layer_get_layer(time_layer), time_frame);
  text_layer_set_font(label, prv_header_font());
  text_layer_set_font(time_layer, prv_header_font());
}

static void prv_destroy_header(Layer **header, TextLayer **label, TextLayer **time_layer) {
  if (*label) {
    text_layer_destroy(*label);
    *label = NULL;
  }
  if (*time_layer) {
    text_layer_destroy(*time_layer);
    *time_layer = NULL;
  }
  if (*header) {
    layer_destroy(*header);
    *header = NULL;
  }
}

static void prv_update_header_time(void) {
  time_t now = time(NULL);
  struct tm *local_time = localtime(&now);

  if (!local_time) {
    prv_copy_string(s_header_time, sizeof(s_header_time), "");
  } else if (clock_is_24h_style()) {
    strftime(s_header_time, sizeof(s_header_time), "%H:%M", local_time);
  } else {
    strftime(s_header_time, sizeof(s_header_time), "%I:%M", local_time);
    if (s_header_time[0] == '0') {
      memmove(s_header_time, s_header_time + 1, strlen(s_header_time));
    }
  }

  if (s_book_time_layer) {
    text_layer_set_text(s_book_time_layer, s_header_time);
  }
  if (s_chapter_time_layer) {
    text_layer_set_text(s_chapter_time_layer, s_header_time);
  }
  if (s_verse_time_layer) {
    text_layer_set_text(s_verse_time_layer, s_header_time);
  }
  if (s_reader_time_layer) {
    text_layer_set_text(s_reader_time_layer, s_header_time);
  }
  if (s_search_time_layer) {
    text_layer_set_text(s_search_time_layer, s_header_time);
  }
}

// Fit the complete reference before handing it to TextLayer: its trailing
// ellipsis otherwise removes the chapter number along with the book name.
static void prv_fit_chapter_header(char *dest, size_t dest_size, const char *name,
                                   uint8_t chapter, TextLayer *label) {
  snprintf(dest, dest_size, "%s %u", name, chapter);
  if (!label) return;
  int16_t width = layer_get_bounds(text_layer_get_layer(label)).size.w - 2;
#if defined(PBL_ROUND)
  // The reference sits on the second header line. Reserve the narrowest
  // chord used by its compact Gothic 14 Bold glyphs, plus the flow inset.
  int16_t radius = width / 2;
  int16_t distance = radius - (BIBBLE_ROUND_HEADER_LABEL_Y + 3);
  int16_t half_chord = radius;
  while (half_chord * half_chord + distance * distance > radius * radius) half_chord--;
  width = half_chord * 2 - BIBBLE_ROUND_TEXT_FLOW_INSET * 2;
#endif
  GFont font = prv_header_font();
  GRect measure = GRect(0, 0, 1000, 100);
  if (graphics_text_layout_get_content_size(dest, font, measure,
        GTextOverflowModeWordWrap, GTextAlignmentLeft).w <= width) return;
  for (int length = (int)strlen(name) - 1; length > 0; length--) {
    snprintf(dest, dest_size, "%.*s.. %u", length, name, chapter);
    if (graphics_text_layout_get_content_size(dest, font, measure,
          GTextOverflowModeWordWrap, GTextAlignmentLeft).w <= width) return;
  }
  snprintf(dest, dest_size, "%u", chapter);
}

static void prv_restore_reader_header(void) {
#if defined(PBL_ROUND)
  if (s_current_book < BIBBLE_BOOK_COUNT) {
    prv_fit_chapter_header(s_reader_reference, sizeof(s_reader_reference),
                           BIBBLE_BOOK_SHORT_NAMES[s_current_book], s_current_chapter,
                           s_reader_reference_layer);
  } else {
    prv_copy_string(s_reader_reference, sizeof(s_reader_reference), s_current_reference);
  }
#else
  if (s_current_book < BIBBLE_BOOK_COUNT) {
    prv_fit_chapter_header(s_reader_reference, sizeof(s_reader_reference),
                           BIBBLE_BOOK_NAMES[s_current_book], s_current_chapter,
                           s_reader_reference_layer);
  } else {
    prv_copy_string(s_reader_reference, sizeof(s_reader_reference), s_current_reference);
  }
#endif

  if (s_reader_reference_layer) {
    text_layer_set_text(s_reader_reference_layer, s_reader_reference);
  }
  prv_update_header_time();
}

static void prv_set_reader_header_label(const char *label) {
  if (s_reader_reference_layer) {
    text_layer_set_text(s_reader_reference_layer, label ? label : "");
  }
}

static void prv_minute_tick_handler(struct tm *tick_time, TimeUnits units_changed) {
  (void)tick_time;
  (void)units_changed;
  prv_update_header_time();
}

static void prv_set_status(const char *status) {
  prv_copy_string(s_status, sizeof(s_status), status);
  prv_update_active_status_layer();
}

static void prv_format_chapter_status(void) {
  if (s_selected_book < BIBBLE_BOOK_COUNT) {
    prv_copy_string(s_chapter_status, sizeof(s_chapter_status), BIBBLE_BOOK_NAMES[s_selected_book]);
  } else {
    prv_copy_string(s_chapter_status, sizeof(s_chapter_status), "Select a chapter");
  }
}

static void prv_format_verse_status(void) {
  if (s_selected_book < BIBBLE_BOOK_COUNT && s_selected_chapter >= 1 &&
      s_selected_chapter <= prv_chapter_count(s_selected_book)) {
    prv_fit_chapter_header(s_verse_status, sizeof(s_verse_status),
                           BIBBLE_BOOK_NAMES[s_selected_book], s_selected_chapter,
                           s_verse_status_layer);
  } else {
    prv_copy_string(s_verse_status, sizeof(s_verse_status), "Select a verse");
  }
}

static void prv_update_status_layers(void) {
  if (s_book_status_layer) {
    if (s_testament_menu) {
      text_layer_set_text(s_book_status_layer,
                          s_book_range_start == 0 ? "Old Testament" : "New Testament");
    } else {
      text_layer_set_text(s_book_status_layer, "Select a book");
    }
  }
  if (s_chapter_status_layer) {
    prv_format_chapter_status();
    text_layer_set_text(s_chapter_status_layer, s_chapter_status);
  }
  if (s_verse_status_layer) {
    prv_format_verse_status();
    text_layer_set_text(s_verse_status_layer, s_verse_status);
  }
  if (s_search_status_layer) {
    text_layer_set_text(s_search_status_layer, s_search_query[0] ? s_search_query : "Bible hits");
  }
}

static void prv_update_active_status_layer(void) {
  Window *top = window_stack_get_top_window();

  if (top == s_book_window && s_book_status_layer) {
    text_layer_set_text(s_book_status_layer, s_status);
  } else if (top == s_chapter_window && s_chapter_status_layer) {
    text_layer_set_text(s_chapter_status_layer, s_status);
  } else if (top == s_verse_window && s_verse_status_layer) {
    text_layer_set_text(s_verse_status_layer, s_status);
  } else if (top == s_search_window && s_search_status_layer) {
    text_layer_set_text(s_search_status_layer, s_status);
  }
}

static void prv_remove_outbox_message(uint8_t index) {
  uint8_t next;

  if (index >= s_outbox_count) {
    return;
  }
  for (next = index + 1; next < s_outbox_count; next += 1) {
    s_outbox_queue[next - 1] = s_outbox_queue[next];
  }
  s_outbox_count -= 1;
}

static void prv_remove_queued_prefetch(void) {
  uint8_t index = s_outbox_busy ? 1 : 0;

  while (index < s_outbox_count) {
    if (s_outbox_queue[index].prefetch) {
      prv_remove_outbox_message(index);
      s_prefetch_in_flight = false;
    } else {
      index += 1;
    }
  }
}

static void prv_remove_queued_page_requests(void) {
  uint8_t index = s_outbox_busy ? 1 : 0;

  while (index < s_outbox_count) {
    if (strcmp(s_outbox_queue[index].type, BIBBLE_MSG_PAGE_REQUEST) == 0) {
      prv_remove_outbox_message(index);
    } else {
      index += 1;
    }
  }
}

static void prv_cancel_page_response_timer(void) {
  if (s_page_response_timer) {
    app_timer_cancel(s_page_response_timer);
    s_page_response_timer = NULL;
  }
}

static void prv_outbox_retry_timer_callback(void *context) {
  (void)context;
  s_outbox_retry_timer = NULL;
  prv_flush_outbox_queue();
}

static void prv_schedule_outbox_retry(void) {
  if (!s_outbox_retry_timer) {
    s_outbox_retry_timer = app_timer_register(BIBBLE_OUTBOX_RETRY_MS, prv_outbox_retry_timer_callback, NULL);
  }
}

static void prv_report_outbox_failure(bool prefetch, bool search, bool report_error) {
  if (prefetch) {
    s_prefetch_in_flight = false;
    return;
  }
  if (search) {
    s_search_loading = false;
  }
  if (report_error) {
    prv_cancel_page_response_timer();
    s_reader_loading = false;
    prv_set_status("Phone link failed");
    prv_set_reader_header_label(s_status);
  }
}

static void prv_finish_outbox_message(bool sent) {
  bool prefetch;
  bool search;
  bool report_error;

  if (!s_outbox_count) {
    s_outbox_busy = false;
    return;
  }

  prefetch = s_outbox_queue[0].prefetch;
  search = strcmp(s_outbox_queue[0].type, BIBBLE_MSG_SEARCH_PAGE_REQUEST) == 0;
  report_error = s_outbox_queue[0].report_error;
  prv_remove_outbox_message(0);
  s_outbox_busy = false;
  if (!sent) {
    prv_report_outbox_failure(prefetch, search, report_error);
  }
  prv_flush_outbox_queue();
}

static bool prv_enqueue_outbox_message(const char *type, const char *payload, bool report_error) {
  bool prefetch = type && strcmp(type, BIBBLE_MSG_PREFETCH_REQUEST) == 0;
  uint8_t first_queued = s_outbox_busy ? 1 : 0;
  uint8_t index;
  BibbleOutgoingMessage *message;

  if (!prefetch) {
    prv_remove_queued_prefetch();

    // Only the newest unsent page request matters.
    if (type && strcmp(type, BIBBLE_MSG_PAGE_REQUEST) == 0) {
      for (index = first_queued; index < s_outbox_count; index += 1) {
        if (strcmp(s_outbox_queue[index].type, BIBBLE_MSG_PAGE_REQUEST) == 0) {
          prv_copy_string(s_outbox_queue[index].payload, sizeof(s_outbox_queue[index].payload), payload);
          prv_flush_outbox_queue();
          return true;
        }
      }
    }
  }

  if (s_outbox_count >= BIBBLE_OUTBOX_QUEUE_SIZE) {
    if (type && strcmp(type, BIBBLE_MSG_SEARCH_PAGE_REQUEST) == 0) {
      s_search_loading = false;
    }
    if (report_error) {
      s_reader_loading = false;
      prv_set_status("Phone queue full");
      prv_set_reader_header_label(s_status);
    }
    return false;
  }

  message = &s_outbox_queue[s_outbox_count];
  message->report_error = report_error;
  message->prefetch = prefetch;
  prv_copy_string(message->type, sizeof(message->type), type);
  prv_copy_string(message->payload, sizeof(message->payload), payload);
  s_outbox_count += 1;
  prv_flush_outbox_queue();
  return true;
}

static void prv_flush_outbox_queue(void) {
  DictionaryIterator *iter;
  AppMessageResult result;

  if (s_outbox_busy || !s_outbox_count) {
    return;
  }

  result = app_message_outbox_begin(&iter);
  if (result == APP_MSG_BUSY) {
    prv_schedule_outbox_retry();
    return;
  }
  if (result != APP_MSG_OK || !iter) {
    prv_finish_outbox_message(false);
    return;
  }

  dict_write_cstring(iter, MESSAGE_KEY_MessageType, s_outbox_queue[0].type);
  dict_write_cstring(iter, MESSAGE_KEY_Payload, s_outbox_queue[0].payload);
  s_outbox_busy = true;
  result = app_message_outbox_send();
  if (result == APP_MSG_BUSY) {
    s_outbox_busy = false;
    prv_schedule_outbox_retry();
  } else if (result != APP_MSG_OK) {
    s_outbox_busy = false;
    prv_finish_outbox_message(false);
  }
}

static bool prv_send_message_internal(const char *type, const char *payload, bool report_error) {
  return prv_enqueue_outbox_message(type, payload, report_error);
}

static bool prv_send_message(const char *type, const char *payload) {
  return prv_send_message_internal(type, payload, true);
}

static BibbleCachedPage *prv_cache_find(uint8_t book, uint8_t chapter, uint16_t page) {
  uint8_t index;

  for (index = 0; index < BIBBLE_PAGE_CACHE_SIZE; index += 1) {
    BibbleCachedPage *entry = &s_page_cache[index];
    if (entry->valid && entry->book == book && entry->chapter == chapter && entry->page == page) {
      entry->last_used = ++s_page_cache_clock;
      return entry;
    }
  }
  return NULL;
}

static void prv_cache_clear(void) {
  memset(s_page_cache, 0, sizeof(s_page_cache));
  s_page_cache_clock = 0;
}

static BibbleCachedPage *prv_cache_store(uint8_t book, uint8_t chapter, uint8_t verse, uint16_t page,
                                         uint16_t page_count, const char *text) {
  BibbleCachedPage *entry = NULL;
  uint8_t index;

  for (index = 0; index < BIBBLE_PAGE_CACHE_SIZE; index += 1) {
    BibbleCachedPage *candidate = &s_page_cache[index];
    if (candidate->valid && candidate->book == book && candidate->chapter == chapter && candidate->page == page) {
      entry = candidate;
      break;
    }
  }

  if (!entry) {
    for (index = 0; index < BIBBLE_PAGE_CACHE_SIZE; index += 1) {
      BibbleCachedPage *candidate = &s_page_cache[index];
      if (!candidate->valid) {
        entry = candidate;
        break;
      }
      if (!entry || candidate->last_used < entry->last_used) {
        entry = candidate;
      }
    }
  }

  if (!entry) {
    return NULL;
  }

  entry->valid = true;
  entry->book = book;
  entry->chapter = chapter;
  entry->verse = verse ? verse : 1;
  entry->page = page ? page : 1;
  entry->page_count = page_count ? page_count : 1;
  entry->last_used = ++s_page_cache_clock;
  prv_copy_string(entry->text, sizeof(entry->text), text && text[0] ? text : "No text");
  return entry;
}

static BibbleCachedPage *prv_cache_find_adjacent(uint8_t book, uint8_t chapter, uint16_t page,
                                                  uint16_t page_count, int direction) {
  uint8_t adjacent_book = book;
  uint8_t adjacent_chapter = chapter;
  uint8_t index;

  if (direction > 0) {
    if (page < page_count) {
      return prv_cache_find(book, chapter, page + 1);
    }
    if (chapter < prv_chapter_count(book)) {
      adjacent_chapter += 1;
    } else if (book + 1 < BIBBLE_BOOK_COUNT) {
      adjacent_book += 1;
      adjacent_chapter = 1;
    } else {
      return NULL;
    }
    return prv_cache_find(adjacent_book, adjacent_chapter, 1);
  }

  if (page > 1) {
    return prv_cache_find(book, chapter, page - 1);
  }
  if (chapter > 1) {
    adjacent_chapter -= 1;
  } else if (book > 0) {
    adjacent_book -= 1;
    adjacent_chapter = prv_chapter_count(adjacent_book);
  } else {
    return NULL;
  }

  for (index = 0; index < BIBBLE_PAGE_CACHE_SIZE; index += 1) {
    BibbleCachedPage *entry = &s_page_cache[index];
    if (entry->valid && entry->book == adjacent_book && entry->chapter == adjacent_chapter &&
        entry->page == entry->page_count) {
      entry->last_used = ++s_page_cache_clock;
      return entry;
    }
  }
  return NULL;
}

// Reading-speed learning: a page reached by turning forward and left by turning
// forward again was read start to finish, so its time over its length is a
// sample of the reader's pace.
static bool s_pending_forward;
static bool s_reading_flow;
static uint32_t s_page_shown_ms;
static uint16_t s_ms_per_char = BIBBLE_DEFAULT_MS_PER_CHAR;

static void prv_apply_cached_page(BibbleCachedPage *entry) {
  if (!entry || !entry->valid) {
    return;
  }

  if (window_stack_get_top_window() != s_reader_window) {
    prv_show_reader_window(entry->book, entry->chapter, entry->verse, false);
  }

  s_current_book = entry->book;
  s_current_chapter = entry->chapter;
  s_current_verse = entry->verse;
  s_current_page = entry->page;
  s_page_count = entry->page_count;
  s_reader_loading = false;
  entry->last_used = ++s_page_cache_clock;
  prv_format_chapter_reference(s_current_reference, sizeof(s_current_reference), entry->book, entry->chapter);
  prv_copy_string(s_reader_text, sizeof(s_reader_text), entry->text);
  s_reading_flow = s_pending_forward;
  s_pending_forward = false;
  s_page_shown_ms = prv_now_ms();
  s_scroll_offset = 0;
  prv_update_reader_layers(true);
  prv_start_prefetch();
  prv_autoscroll_schedule();
}

static bool prv_show_cached_adjacent(int direction) {
  BibbleCachedPage *entry = prv_cache_find_adjacent(s_current_book, s_current_chapter, s_current_page,
                                                     s_page_count, direction);
  if (!entry) {
    return false;
  }
  prv_apply_cached_page(entry);
  return true;
}

static void prv_set_cursor_from_page(BibblePageCursor *cursor, const BibbleCachedPage *entry) {
  if (!cursor || !entry) {
    return;
  }
  cursor->book = entry->book;
  cursor->chapter = entry->chapter;
  cursor->page = entry->page;
  cursor->page_count = entry->page_count;
}

static bool prv_cursor_is_boundary(const BibblePageCursor *cursor, int direction) {
  if (direction > 0) {
    return cursor->book + 1 == BIBBLE_BOOK_COUNT &&
           cursor->chapter == prv_chapter_count(cursor->book) && cursor->page >= cursor->page_count;
  }
  return cursor->book == 0 && cursor->chapter == 1 && cursor->page <= 1;
}

static void prv_continue_prefetch(void) {
  while (s_prefetch_step < BIBBLE_PREFETCH_STEP_COUNT) {
    BibbleCachedPage *cached;
    BibblePageCursor *cursor;
    char payload[64];
    int direction = BIBBLE_PREFETCH_DIRECTIONS[s_prefetch_step];

    cursor = direction > 0 ? &s_prefetch_forward_cursor : &s_prefetch_backward_cursor;
    if (prv_cursor_is_boundary(cursor, direction)) {
      s_prefetch_step += 1;
      continue;
    }

    cached = prv_cache_find_adjacent(cursor->book, cursor->chapter, cursor->page, cursor->page_count, direction);
    if (cached) {
      prv_set_cursor_from_page(cursor, cached);
      s_prefetch_step += 1;
      continue;
    }

    snprintf(payload, sizeof(payload), "%u|%u|%u|%d|%u", cursor->book, cursor->chapter,
             cursor->page, direction, s_prefetch_generation);
    if (prv_send_message_internal(BIBBLE_MSG_PREFETCH_REQUEST, payload, false)) {
      s_prefetch_direction = direction;
      s_prefetch_in_flight = true;
    }
    return;
  }
  s_prefetch_in_flight = false;
}

static void prv_start_prefetch(void) {
  s_prefetch_generation += 1;
  if (!s_prefetch_generation) {
    s_prefetch_generation = 1;
  }
  s_prefetch_step = 0;
  s_prefetch_in_flight = false;
  s_prefetch_forward_cursor = (BibblePageCursor) {
    .book = s_current_book,
    .chapter = s_current_chapter,
    .page = s_current_page,
    .page_count = s_page_count,
  };
  s_prefetch_backward_cursor = s_prefetch_forward_cursor;
  prv_continue_prefetch();
}

static void prv_ready_timer_callback(void *context) {
  (void)context;
  s_ready_timer = NULL;
  prv_send_message(BIBBLE_MSG_READY, "");
}

static void prv_invalidate_page_request(void) {
  s_page_request_generation += 1;
  if (!s_page_request_generation) {
    s_page_request_generation = 1;
  }
}

static void prv_page_response_timeout_callback(void *context) {
  (void)context;
  s_page_response_timer = NULL;
  prv_remove_queued_page_requests();
  prv_invalidate_page_request();
  s_reader_loading = false;
  prv_set_status("Phone response timed out");
  prv_set_reader_header_label(s_status);
}

static void prv_start_page_response_timer(void) {
  prv_cancel_page_response_timer();
  s_page_response_timer = app_timer_register(BIBBLE_PAGE_RESPONSE_TIMEOUT_MS,
                                             prv_page_response_timeout_callback, NULL);
}

static void prv_request_page(uint8_t book, uint8_t chapter, uint8_t verse, uint16_t page) {
  char payload[48];

  s_prefetch_generation += 1;
  s_prefetch_in_flight = false;
  s_reader_loading = true;
  prv_invalidate_page_request();

  snprintf(payload, sizeof(payload), "%u|%u|%u|%u|%u", book, chapter, verse, page,
           s_page_request_generation);
  if (prv_send_message(BIBBLE_MSG_PAGE_REQUEST, payload)) {
    prv_start_page_response_timer();
  }
}

static void prv_page_request_timer_callback(void *context) {
  (void)context;
  s_page_request_timer = NULL;
  prv_request_page(s_pending_page_book, s_pending_page_chapter, s_pending_page_verse, s_pending_page);
}

static void prv_schedule_page_request(uint8_t book, uint8_t chapter, uint8_t verse, uint16_t page) {
  if (s_page_request_timer) {
    app_timer_cancel(s_page_request_timer);
    s_page_request_timer = NULL;
  }

  s_pending_page_book = book;
  s_pending_page_chapter = chapter;
  s_pending_page_verse = verse;
  s_pending_page = page;
  s_page_request_timer = app_timer_register(BIBBLE_PAGE_REQUEST_DELAY_MS, prv_page_request_timer_callback, NULL);
}

static void prv_cancel_page_request(void) {
  if (s_page_request_timer) {
    app_timer_cancel(s_page_request_timer);
    s_page_request_timer = NULL;
  }
  prv_remove_queued_page_requests();
  prv_cancel_page_response_timer();
  prv_invalidate_page_request();
  s_reader_loading = false;
}

static void prv_request_next_page(void) {
  uint8_t book = s_current_book;
  uint8_t chapter = s_current_chapter;

  if (s_reader_loading) {
    return;
  }
  if (prv_show_cached_adjacent(1)) {
    return;
  }
  if (s_current_page < s_page_count) {
    prv_request_page(book, chapter, 0, s_current_page + 1);
    return;
  }
  if (chapter < prv_chapter_count(book)) {
    prv_request_page(book, chapter + 1, 1, 1);
    return;
  }
  if (book + 1 < BIBBLE_BOOK_COUNT) {
    prv_request_page(book + 1, 1, 1, 1);
    return;
  }
  prv_set_reader_header_label("End");
}

static AppTimer *s_autoscroll_timer;
static AppTimer *s_autoscroll_tick_timer;

static bool prv_reader_at_end(void) {
  return s_current_book + 1 == BIBBLE_BOOK_COUNT &&
         s_current_chapter == prv_chapter_count(s_current_book) && s_current_page >= s_page_count;
}

static void prv_autoscroll_cancel_timers(void) {
  if (s_autoscroll_timer) {
    app_timer_cancel(s_autoscroll_timer);
    s_autoscroll_timer = NULL;
  }
  if (s_autoscroll_tick_timer) {
    app_timer_cancel(s_autoscroll_tick_timer);
    s_autoscroll_tick_timer = NULL;
  }
}

static void prv_autoscroll_tick(void *context) {
  (void)context;
  s_autoscroll_tick_timer = NULL;
  if (!s_autoscroll) {
    return;
  }
  if (s_reader_body_layer) {
    layer_mark_dirty(s_reader_body_layer);
  }
  s_autoscroll_tick_timer = app_timer_register(BIBBLE_AUTOSCROLL_TICK_MS, prv_autoscroll_tick, NULL);
}

static void prv_autoscroll_fire(void *context) {
  (void)context;
  s_autoscroll_timer = NULL;
  if (!s_autoscroll) {
    return;
  }
  if (prv_reader_at_end()) {
    prv_autoscroll_stop(true);
    return;
  }
  s_pending_forward = true;
  prv_request_next_page();
}

static void prv_autoscroll_stop(bool notify) {
  bool was_on = s_autoscroll;

  s_autoscroll = false;
  s_autoscroll_duration_ms = 0;
  prv_autoscroll_cancel_timers();
  if (s_reader_body_layer) {
    layer_mark_dirty(s_reader_body_layer);
  }
  if (was_on && notify) {
    vibes_double_pulse();
  }
}

// Lines advance by the font size, so a page is as tall as its line count.
static int16_t prv_page_height(const char *text) {
  int16_t lines = 0;
  const char *cursor = text;

  while (cursor && *cursor) {
    const char *end = strchr(cursor, '\n');
    lines += 1;
    if (!end) break;
    cursor = end + 1;
  }
  return lines * s_font_size;
}

static uint32_t s_smooth_step_ms;

static void prv_smooth_step(void *context) {
  int16_t height = prv_page_height(s_reader_text);

  (void)context;
  s_autoscroll_timer = NULL;
  if (!s_autoscroll) {
    return;
  }
  if (s_scroll_offset < height) {
    s_scroll_offset += 1;
    if (s_reader_body_layer) {
      layer_mark_dirty(s_reader_body_layer);
    }
  }
  if (s_scroll_offset < height) {
    s_autoscroll_timer = app_timer_register(s_smooth_step_ms, prv_smooth_step, NULL);
    return;
  }
  if (prv_reader_at_end()) {
    prv_autoscroll_stop(true);
    return;
  }
  // The page has scrolled off: show the next one (already on screen beneath it
  // when prefetched). Applying it reschedules; a phone fetch reschedules on arrival.
  if (!s_reader_loading) {
    s_pending_forward = true;
    prv_request_next_page();
  }
  if (s_autoscroll && !s_autoscroll_timer && !s_reader_loading) {
    s_autoscroll_timer = app_timer_register(s_smooth_step_ms, prv_smooth_step, NULL);
  }
}

// Time on a page = its length at the learned pace, so long pages linger.
static void prv_autoscroll_schedule(void) {
  uint32_t duration;

  prv_autoscroll_cancel_timers();
  if (!s_autoscroll || s_reader_loading || !s_reader_text[0]) {
    return;
  }
  duration = (uint32_t)strlen(s_reader_text) * s_ms_per_char;
  if (duration < BIBBLE_AUTOSCROLL_MIN_MS) {
    duration = BIBBLE_AUTOSCROLL_MIN_MS;
  } else if (duration > BIBBLE_AUTOSCROLL_MAX_MS) {
    duration = BIBBLE_AUTOSCROLL_MAX_MS;
  }
  if (s_smooth_scroll) {
    int16_t height = prv_page_height(s_reader_text);

    if (height > 0) {
      s_smooth_step_ms = duration / (uint32_t)height;
      if (s_smooth_step_ms < BIBBLE_SMOOTH_MIN_STEP_MS) {
        s_smooth_step_ms = BIBBLE_SMOOTH_MIN_STEP_MS;
      }
      s_autoscroll_duration_ms = 0;
      s_autoscroll_timer = app_timer_register(s_smooth_step_ms, prv_smooth_step, NULL);
      return;
    }
  }
  s_autoscroll_start_ms = prv_now_ms();
  s_autoscroll_duration_ms = duration;
  s_autoscroll_timer = app_timer_register(duration, prv_autoscroll_fire, NULL);
  s_autoscroll_tick_timer = app_timer_register(BIBBLE_AUTOSCROLL_TICK_MS, prv_autoscroll_tick, NULL);
  if (s_reader_body_layer) {
    layer_mark_dirty(s_reader_body_layer);
  }
}

static void prv_request_previous_page(void) {
  uint8_t book = s_current_book;
  uint8_t chapter = s_current_chapter;

  if (s_reader_loading) {
    return;
  }
  if (prv_show_cached_adjacent(-1)) {
    return;
  }
  if (s_current_page > 1) {
    prv_request_page(book, chapter, 0, s_current_page - 1);
    return;
  }
  if (chapter > 1) {
    prv_request_page(book, chapter - 1, 0, 999);
    return;
  }
  if (book > 0) {
    book -= 1;
    prv_request_page(book, prv_chapter_count(book), 0, 999);
    return;
  }
  prv_set_reader_header_label("Beginning");
}

static uint16_t prv_grid_item_count(BibbleGridKind kind) {
  switch (kind) {
    case BibbleGridKindBook:
      return s_book_range_count;
    case BibbleGridKindChapter:
      return prv_chapter_count(s_selected_book);
    case BibbleGridKindVerse:
      return prv_verse_count(s_selected_book, s_selected_chapter);
    default:
      return 0;
  }
}

static uint16_t prv_grid_selected_index(BibbleGridKind kind) {
  switch (kind) {
    case BibbleGridKindBook:
      return s_selected_book >= s_book_range_start ? s_selected_book - s_book_range_start : 0;
    case BibbleGridKindChapter:
      return s_selected_chapter_index;
    case BibbleGridKindVerse:
      return s_selected_verse_index;
    default:
      return 0;
  }
}

static void prv_grid_set_selected_index(BibbleGridKind kind, uint16_t index) {
  switch (kind) {
    case BibbleGridKindBook:
      s_selected_book = (uint8_t)(s_book_range_start + index);
      break;
    case BibbleGridKindChapter:
      s_selected_chapter_index = index;
      s_selected_chapter = (uint8_t)(index + 1);
      break;
    case BibbleGridKindVerse:
      s_selected_verse_index = index;
      break;
    default:
      break;
  }
}

static ScrollLayer *prv_grid_scroll_layer(BibbleGridKind kind) {
  switch (kind) {
    case BibbleGridKindBook:
      return s_book_scroll_layer;
    case BibbleGridKindChapter:
      return s_chapter_scroll_layer;
    case BibbleGridKindVerse:
      return s_verse_scroll_layer;
    default:
      return NULL;
  }
}

static Layer *prv_grid_content_layer(BibbleGridKind kind) {
  switch (kind) {
    case BibbleGridKindBook:
      return s_book_grid_layer;
    case BibbleGridKindChapter:
      return s_chapter_grid_layer;
    case BibbleGridKindVerse:
      return s_verse_grid_layer;
    default:
      return NULL;
  }
}

static int prv_grid_columns(BibbleGridKind kind) {
  if (s_testament_menu && kind == BibbleGridKindBook) {
    return 1;
  }
  return BIBBLE_GRID_COLUMNS;
}

static int prv_grid_content_height(BibbleGridKind kind, int viewport_height) {
  int columns = prv_grid_columns(kind);
  uint16_t rows = (prv_grid_item_count(kind) + columns - 1) / columns;
  int content_height = rows * prv_grid_cell_height();

  return content_height < viewport_height ? viewport_height : content_height;
}

static int prv_clamp_grid_offset(BibbleGridKind kind, int offset_y) {
  ScrollLayer *scroll_layer = prv_grid_scroll_layer(kind);
  Layer *scroll_root;
  GRect bounds;
  GSize content_size;
  int min_y;

  if (!scroll_layer) {
    return offset_y;
  }

  scroll_root = scroll_layer_get_layer(scroll_layer);
  bounds = layer_get_bounds(scroll_root);
  content_size = scroll_layer_get_content_size(scroll_layer);
  min_y = bounds.size.h - content_size.h;
  if (min_y > 0) {
    min_y = 0;
  }
  if (offset_y > 0) {
    return 0;
  }
  if (offset_y < min_y) {
    return min_y;
  }
  return offset_y;
}

static void prv_grid_ensure_selected_visible(BibbleGridKind kind, bool animated) {
  ScrollLayer *scroll_layer = prv_grid_scroll_layer(kind);
  Layer *scroll_root;
  GRect bounds;
  GPoint offset;
  uint16_t selected = prv_grid_selected_index(kind);
  int cell_top;
  int cell_bottom;
  int viewport_top;
  int viewport_bottom;
  int next_y;
  int cell_height = prv_grid_cell_height();

  if (!scroll_layer || selected >= prv_grid_item_count(kind)) {
    return;
  }

  scroll_root = scroll_layer_get_layer(scroll_layer);
  bounds = layer_get_bounds(scroll_root);
  offset = scroll_layer_get_content_offset(scroll_layer);
  cell_top = (selected / prv_grid_columns(kind)) * cell_height;
  cell_bottom = cell_top + cell_height;
  viewport_top = -offset.y;
  viewport_bottom = viewport_top + bounds.size.h;
  next_y = offset.y;

  // Keep a neighbouring row visible past the selection when the viewport has
  // room, so the selector never sits against the top or bottom edge mid-list.
  if (bounds.size.h >= cell_height * 3) {
    cell_top -= cell_height;
    cell_bottom += cell_height;
  }

  if (cell_top < viewport_top) {
    next_y = -cell_top;
  } else if (cell_bottom > viewport_bottom) {
    next_y = -(cell_bottom - bounds.size.h);
  }

  scroll_layer_set_content_offset(scroll_layer, GPoint(0, prv_clamp_grid_offset(kind, next_y)), animated);
}

static void prv_grid_reload(BibbleGridKind kind) {
  ScrollLayer *scroll_layer = prv_grid_scroll_layer(kind);
  Layer *grid_layer = prv_grid_content_layer(kind);
  Layer *scroll_root;
  GRect bounds;
  GRect frame;
  int content_height;

  if (!scroll_layer || !grid_layer) {
    return;
  }

  scroll_root = scroll_layer_get_layer(scroll_layer);
  bounds = layer_get_bounds(scroll_root);
  content_height = prv_grid_content_height(kind, bounds.size.h);
  frame = GRect(0, 0, bounds.size.w, content_height);
  layer_set_frame(grid_layer, frame);
  scroll_layer_set_content_size(scroll_layer, GSize(bounds.size.w, content_height));
  layer_mark_dirty(grid_layer);
  prv_grid_ensure_selected_visible(kind, false);
}

static const char *prv_grid_item_label(BibbleGridKind kind, uint16_t index, char *buffer, size_t buffer_size) {
  if (kind == BibbleGridKindBook) {
    uint16_t book = s_book_range_start + index;
    if (book >= BIBBLE_BOOK_COUNT) {
      return "";
    }
    return prv_grid_columns(kind) == 1 ? BIBBLE_BOOK_NAMES[book] : BIBBLE_BOOK_SHORT_NAMES[book];
  }

  snprintf(buffer, buffer_size, "%u", (unsigned int)(index + 1));
  return buffer;
}

static void prv_grid_draw(BibbleGridKind kind, Layer *layer, GContext *ctx) {
  GRect bounds = layer_get_bounds(layer);
  GFont font = kind == BibbleGridKindBook ? prv_selected_font() : prv_grid_font();
  int16_t cell_height = prv_grid_cell_height();
  uint16_t count = prv_grid_item_count(kind);
  uint16_t selected = prv_grid_selected_index(kind);
  ScrollLayer *scroll_layer = prv_grid_scroll_layer(kind);
  int visible_top = 0;
  int visible_bottom = bounds.size.h;
  uint16_t first_index;
  uint16_t last_index;
  uint16_t index;
  int columns = prv_grid_columns(kind);

  if (scroll_layer) {
    GPoint offset = scroll_layer_get_content_offset(scroll_layer);
    GRect scroll_bounds = layer_get_bounds(scroll_layer_get_layer(scroll_layer));
    visible_top = -offset.y;
    visible_bottom = visible_top + scroll_bounds.size.h;
  }

  if (visible_top < 0) {
    visible_top = 0;
  }
  if (visible_bottom > bounds.size.h) {
    visible_bottom = bounds.size.h;
  }
  if (visible_bottom < visible_top) {
    visible_bottom = visible_top;
  }

  first_index = (visible_top / cell_height) * columns;
  last_index = ((visible_bottom + cell_height - 1) / cell_height) * columns;
  if (last_index > count) {
    last_index = count;
  }

  graphics_context_set_fill_color(ctx, prv_bg());
  graphics_fill_rect(ctx, GRect(0, visible_top, bounds.size.w, visible_bottom - visible_top), 0, GCornerNone);

  for (index = first_index; index < last_index; index += 1) {
    char label[8];
    uint8_t col = index % columns;
    uint16_t row = index / columns;
    int16_t cell_top = row * cell_height;
    int16_t x = (bounds.size.w * col) / columns;
    int16_t next_x = (bounds.size.w * (col + 1)) / columns;
    GRect cell = GRect(x, cell_top, next_x - x, cell_height);
    GRect text_frame = GRect(cell.origin.x + 1, cell.origin.y + 2, cell.size.w - 2, cell.size.h - 4);
    bool is_selected = index == selected;

    if (is_selected) {
      graphics_context_set_fill_color(ctx, prv_fg());
      graphics_fill_rect(ctx, cell, 0, GCornerNone);
      graphics_context_set_stroke_color(ctx, prv_bg());
      graphics_context_set_text_color(ctx, prv_bg());
    } else {
      graphics_context_set_stroke_color(ctx, prv_fg());
      graphics_context_set_text_color(ctx, prv_fg());
    }

    if (columns == 1) {
      // Menu-style row: full name, left aligned, separated by a hairline.
      int16_t line_height = graphics_text_layout_get_content_size(
        "Ag", font, GRect(0, 0, cell.size.w, cell.size.h), GTextOverflowModeTrailingEllipsis,
        GTextAlignmentLeft).h;
      GRect row_frame = GRect(cell.origin.x + 6, cell.origin.y + (cell.size.h - line_height) / 2 - 3,
                              cell.size.w - 12, line_height + 4);
      if (!is_selected) {
        graphics_draw_line(ctx, GPoint(cell.origin.x, cell.origin.y + cell.size.h - 1),
                           GPoint(cell.origin.x + cell.size.w - 1, cell.origin.y + cell.size.h - 1));
      }
      graphics_draw_text(ctx, prv_grid_item_label(kind, index, label, sizeof(label)), font, row_frame,
                         GTextOverflowModeTrailingEllipsis,
                         PBL_IF_ROUND_ELSE(GTextAlignmentCenter, GTextAlignmentLeft), NULL);
      continue;
    }

    graphics_draw_rect(ctx, cell);
    graphics_draw_text(ctx, prv_grid_item_label(kind, index, label, sizeof(label)), font, text_frame,
                       GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter, NULL);
  }
}

static void prv_book_grid_update_proc(Layer *layer, GContext *ctx) {
  prv_grid_draw(BibbleGridKindBook, layer, ctx);
}

static void prv_chapter_grid_update_proc(Layer *layer, GContext *ctx) {
  prv_grid_draw(BibbleGridKindChapter, layer, ctx);
}

static void prv_verse_grid_update_proc(Layer *layer, GContext *ctx) {
  prv_grid_draw(BibbleGridKindVerse, layer, ctx);
}

static void prv_grid_window_load_common(Window *window, BibbleGridKind kind, ScrollLayer **scroll_out,
                                        Layer **grid_out, Layer **header_out, TextLayer **status_out,
                                        TextLayer **time_out, LayerUpdateProc update_proc) {
  Layer *root = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(root);
  GRect grid_frame = prv_grid_frame_for_bounds(bounds);
  int content_height = prv_grid_content_height(kind, grid_frame.size.h);

  window_set_background_color(window, prv_bg());
  prv_create_header(root, bounds, header_out, status_out, time_out);

  *scroll_out = scroll_layer_create(grid_frame);
  scroll_layer_set_shadow_hidden(*scroll_out, true);
  layer_set_clips(scroll_layer_get_layer(*scroll_out), true);
  layer_add_child(root, scroll_layer_get_layer(*scroll_out));

  *grid_out = layer_create(GRect(0, 0, grid_frame.size.w, content_height));
  layer_set_update_proc(*grid_out, update_proc);
  scroll_layer_set_content_size(*scroll_out, GSize(grid_frame.size.w, content_height));
  scroll_layer_add_child(*scroll_out, *grid_out);

  window_set_click_config_provider(window, prv_grid_click_config_provider);
  prv_update_status_layers();
  prv_update_header_time();
  prv_grid_ensure_selected_visible(kind, false);
}

static void prv_grid_window_unload_common(ScrollLayer **scroll_layer, Layer **grid_layer, Layer **header_layer,
                                          TextLayer **status_layer, TextLayer **time_layer) {
  if (*grid_layer) {
    layer_destroy(*grid_layer);
    *grid_layer = NULL;
  }
  if (*scroll_layer) {
    scroll_layer_destroy(*scroll_layer);
    *scroll_layer = NULL;
  }
  prv_destroy_header(header_layer, status_layer, time_layer);
}

static void prv_book_window_load(Window *window) {
  prv_grid_window_load_common(window, BibbleGridKindBook, &s_book_scroll_layer, &s_book_grid_layer,
                              &s_book_header_layer, &s_book_status_layer, &s_book_time_layer,
                              prv_book_grid_update_proc);
}

static void prv_book_window_appear(Window *window) {
  (void)window;
  prv_update_status_layers();
  prv_grid_reload(BibbleGridKindBook);
}

static void prv_book_window_unload(Window *window) {
  (void)window;
  prv_grid_window_unload_common(&s_book_scroll_layer, &s_book_grid_layer, &s_book_header_layer,
                                &s_book_status_layer, &s_book_time_layer);
}

static void prv_chapter_window_load(Window *window) {
  prv_grid_window_load_common(window, BibbleGridKindChapter, &s_chapter_scroll_layer, &s_chapter_grid_layer,
                              &s_chapter_header_layer, &s_chapter_status_layer, &s_chapter_time_layer,
                              prv_chapter_grid_update_proc);
}

static void prv_chapter_window_appear(Window *window) {
  (void)window;
  prv_update_status_layers();
}

static void prv_chapter_window_unload(Window *window) {
  (void)window;
  prv_grid_window_unload_common(&s_chapter_scroll_layer, &s_chapter_grid_layer, &s_chapter_header_layer,
                                &s_chapter_status_layer, &s_chapter_time_layer);
}

static void prv_verse_window_load(Window *window) {
  prv_grid_window_load_common(window, BibbleGridKindVerse, &s_verse_scroll_layer, &s_verse_grid_layer,
                              &s_verse_header_layer, &s_verse_status_layer, &s_verse_time_layer,
                              prv_verse_grid_update_proc);
}

static void prv_verse_window_appear(Window *window) {
  (void)window;
  prv_update_status_layers();
}

static void prv_verse_window_unload(Window *window) {
  (void)window;
  prv_grid_window_unload_common(&s_verse_scroll_layer, &s_verse_grid_layer, &s_verse_header_layer,
                                &s_verse_status_layer, &s_verse_time_layer);
}

static int prv_search_content_height(int viewport_height) {
  int content_height = s_search_hit_count * BIBBLE_SEARCH_ROW_HEIGHT;
  return content_height < viewport_height ? viewport_height : content_height;
}

static int prv_clamp_search_offset(int offset_y) {
  Layer *scroll_root;
  GRect bounds;
  GSize content_size;
  int min_y;

  if (!s_search_scroll_layer) {
    return offset_y;
  }
  scroll_root = scroll_layer_get_layer(s_search_scroll_layer);
  bounds = layer_get_bounds(scroll_root);
  content_size = scroll_layer_get_content_size(s_search_scroll_layer);
  min_y = bounds.size.h - content_size.h;
  if (min_y > 0) {
    min_y = 0;
  }
  if (offset_y > 0) {
    return 0;
  }
  if (offset_y < min_y) {
    return min_y;
  }
  return offset_y;
}

static void prv_search_ensure_selected_visible(bool animated) {
  Layer *scroll_root;
  GRect bounds;
  GPoint offset;
  int row_top;
  int row_bottom;
  int viewport_top;
  int viewport_bottom;
  int next_y;

  if (!s_search_scroll_layer || s_search_selected_index >= s_search_hit_count) {
    return;
  }
  scroll_root = scroll_layer_get_layer(s_search_scroll_layer);
  bounds = layer_get_bounds(scroll_root);
  offset = scroll_layer_get_content_offset(s_search_scroll_layer);
  row_top = s_search_selected_index * BIBBLE_SEARCH_ROW_HEIGHT;
  row_bottom = row_top + BIBBLE_SEARCH_ROW_HEIGHT;
  viewport_top = -offset.y;
  viewport_bottom = viewport_top + bounds.size.h;
  next_y = offset.y;

  if (row_top < viewport_top) {
    next_y = -row_top;
  } else if (row_bottom > viewport_bottom) {
    next_y = -(row_bottom - bounds.size.h);
  }
  scroll_layer_set_content_offset(s_search_scroll_layer,
                                  GPoint(0, prv_clamp_search_offset(next_y)), animated);
}

static void prv_search_reload(void) {
  Layer *scroll_root;
  GRect bounds;
  GRect frame;
  int content_height;

  if (!s_search_scroll_layer || !s_search_list_layer) {
    return;
  }
  scroll_root = scroll_layer_get_layer(s_search_scroll_layer);
  bounds = layer_get_bounds(scroll_root);
  content_height = prv_search_content_height(bounds.size.h);
  frame = GRect(0, 0, bounds.size.w, content_height);
  layer_set_frame(s_search_list_layer, frame);
  scroll_layer_set_content_size(s_search_scroll_layer, GSize(bounds.size.w, content_height));
  scroll_layer_set_content_offset(s_search_scroll_layer, GPointZero, false);
  layer_mark_dirty(s_search_list_layer);
  prv_search_ensure_selected_visible(false);
}

static bool prv_draw_search_excerpt_segment(GContext *ctx, const char *text, GFont font,
                                            GRect frame, int *cursor_x) {
  int right = frame.origin.x + frame.size.w;
  int remaining = right - *cursor_x;
  GSize natural_size;

  if (!text || !text[0]) {
    return true;
  }
  if (remaining <= 0) {
    return false;
  }

  natural_size = graphics_text_layout_get_content_size(
    text, font, GRect(0, 0, 1000, frame.size.h),
    GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft);
  if (natural_size.w > remaining) {
    graphics_draw_text(ctx, text, font,
                       GRect(*cursor_x, frame.origin.y, remaining, frame.size.h),
                       GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft, NULL);
    return false;
  }

  graphics_draw_text(ctx, text, font,
                     GRect(*cursor_x, frame.origin.y, remaining, frame.size.h),
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft, NULL);
  *cursor_x += natural_size.w;
  return true;
}

static void prv_draw_search_excerpt(GContext *ctx, const char *marked_text, GRect frame) {
  GFont regular_font = prv_search_excerpt_font();
  GFont hit_font = prv_search_hit_font();
  char segment[BIBBLE_SEARCH_EXCERPT_LENGTH];
  size_t segment_length = 0;
  int cursor_x = frame.origin.x;
  bool highlighted = false;
  const char *cursor = marked_text ? marked_text : "";

  while (*cursor) {
    if (*cursor == '{' || *cursor == '}') {
      segment[segment_length] = '\0';
      if (!prv_draw_search_excerpt_segment(ctx, segment,
                                           highlighted ? hit_font : regular_font,
                                           frame, &cursor_x)) {
        return;
      }
      segment_length = 0;
      highlighted = *cursor == '{';
    } else if (segment_length + 1 < sizeof(segment)) {
      segment[segment_length++] = *cursor;
    }
    cursor += 1;
  }

  segment[segment_length] = '\0';
  prv_draw_search_excerpt_segment(ctx, segment,
                                  highlighted ? hit_font : regular_font,
                                  frame, &cursor_x);
}

static void prv_draw_search_empty_state(GContext *ctx, GRect bounds) {
  const int16_t horizontal_padding = 4;
  const int16_t vertical_padding = 8;
  const int16_t gap = 6;
  GFont title_font = prv_search_reference_font();
  GFont query_font = prv_search_excerpt_font();
  int16_t text_width = bounds.size.w - (horizontal_padding * 2);
  int16_t max_height = bounds.size.h - (vertical_padding * 2);
  GSize title_size;
  GSize query_size;
  int16_t query_height;
  int16_t content_height;
  int16_t content_y;
  char heard[BIBBLE_DICTATION_LENGTH + 16];

  snprintf(heard, sizeof(heard), "Heard:\n\"%s\"", s_search_query);
  title_size = graphics_text_layout_get_content_size(
    "No Bible hits", title_font, GRect(0, 0, text_width, max_height),
    GTextOverflowModeWordWrap, GTextAlignmentCenter);
  query_size = graphics_text_layout_get_content_size(
    heard, query_font, GRect(0, 0, text_width, max_height),
    GTextOverflowModeWordWrap, GTextAlignmentCenter);
  query_height = query_size.h;
  if (title_size.h + gap + query_height > max_height) {
    query_height = max_height - title_size.h - gap;
  }
  if (query_height < 0) {
    query_height = 0;
  }
  content_height = title_size.h + gap + query_height;
  content_y = (bounds.size.h - content_height) / 2;

  graphics_context_set_text_color(ctx, prv_fg());
  graphics_draw_text(ctx, "No Bible hits", title_font,
                     GRect(horizontal_padding, content_y, text_width, title_size.h),
                     GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
  graphics_draw_text(ctx, heard, query_font,
                     GRect(horizontal_padding, content_y + title_size.h + gap,
                           text_width, query_height),
                     GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
}

static void prv_search_list_update_proc(Layer *layer, GContext *ctx) {
  GRect bounds = layer_get_bounds(layer);
  GFont reference_font = prv_search_reference_font();
  GPoint offset = s_search_scroll_layer
    ? scroll_layer_get_content_offset(s_search_scroll_layer)
    : GPointZero;
  GRect viewport = s_search_scroll_layer
    ? layer_get_bounds(scroll_layer_get_layer(s_search_scroll_layer))
    : bounds;
  int visible_top = -offset.y;
  int visible_bottom = visible_top + viewport.size.h;
  uint8_t first_index;
  uint8_t last_index;
  uint8_t index;

  if (visible_top < 0) {
    visible_top = 0;
  }
  if (visible_bottom > bounds.size.h) {
    visible_bottom = bounds.size.h;
  }
  graphics_context_set_fill_color(ctx, prv_bg());
  graphics_fill_rect(ctx, GRect(0, visible_top, bounds.size.w, visible_bottom - visible_top),
                     0, GCornerNone);

  if (!s_search_loading && !s_search_hit_count) {
    prv_draw_search_empty_state(ctx, bounds);
    return;
  }

  first_index = visible_top / BIBBLE_SEARCH_ROW_HEIGHT;
  last_index = (visible_bottom + BIBBLE_SEARCH_ROW_HEIGHT - 1) / BIBBLE_SEARCH_ROW_HEIGHT;
  if (last_index > s_search_hit_count) {
    last_index = s_search_hit_count;
  }

  for (index = first_index; index < last_index; index += 1) {
    BibbleSearchHit *hit = &s_search_hits[index];
    GRect cell = GRect(0, index * BIBBLE_SEARCH_ROW_HEIGHT,
                       bounds.size.w, BIBBLE_SEARCH_ROW_HEIGHT);
    GRect reference_frame = GRect(4, cell.origin.y, bounds.size.w - 8, 21);
    GRect excerpt_frame = GRect(4, cell.origin.y + 19, bounds.size.w - 8, 18);
    bool selected = index == s_search_selected_index;
    char reference[BIBBLE_REF_LENGTH];

    if (!hit->valid || hit->book >= BIBBLE_BOOK_COUNT) {
      continue;
    }
    snprintf(reference, sizeof(reference), "%s %u:%u", BIBBLE_BOOK_NAMES[hit->book],
             hit->chapter, hit->verse);

    graphics_context_set_fill_color(ctx, selected ? prv_fg() : prv_bg());
    graphics_fill_rect(ctx, cell, 0, GCornerNone);
    graphics_context_set_stroke_color(ctx, selected ? prv_bg() : prv_fg());
    graphics_context_set_text_color(ctx, selected ? prv_bg() : prv_fg());
    graphics_draw_rect(ctx, cell);
    graphics_draw_text(ctx, reference, reference_font, reference_frame,
                       GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft, NULL);
    prv_draw_search_excerpt(ctx, hit->excerpt, excerpt_frame);
  }
}

static void prv_search_window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(root);
  GRect list_frame = prv_search_frame_for_bounds(bounds);
  int content_height = prv_search_content_height(list_frame.size.h);

  window_set_background_color(window, prv_bg());
  prv_create_header(root, bounds, &s_search_header_layer, &s_search_status_layer,
                    &s_search_time_layer);
  text_layer_set_text(s_search_status_layer, s_search_query[0] ? s_search_query : "Bible hits");

  s_search_scroll_layer = scroll_layer_create(list_frame);
  scroll_layer_set_shadow_hidden(s_search_scroll_layer, true);
  layer_set_clips(scroll_layer_get_layer(s_search_scroll_layer), true);
  layer_add_child(root, scroll_layer_get_layer(s_search_scroll_layer));

  s_search_list_layer = layer_create(GRect(0, 0, list_frame.size.w, content_height));
  layer_set_update_proc(s_search_list_layer, prv_search_list_update_proc);
  scroll_layer_set_content_size(s_search_scroll_layer, GSize(list_frame.size.w, content_height));
  scroll_layer_add_child(s_search_scroll_layer, s_search_list_layer);

  window_set_click_config_provider(window, prv_search_click_config_provider);
  prv_update_header_time();
  prv_search_ensure_selected_visible(false);
}

static void prv_search_window_appear(Window *window) {
  (void)window;
  if (s_search_status_layer) {
    text_layer_set_text(s_search_status_layer, s_search_query[0] ? s_search_query : "Bible hits");
  }
  prv_update_header_time();
  prv_search_reload();
}

static void prv_search_window_unload(Window *window) {
  (void)window;
  if (s_search_list_layer) {
    layer_destroy(s_search_list_layer);
    s_search_list_layer = NULL;
  }
  if (s_search_scroll_layer) {
    scroll_layer_destroy(s_search_scroll_layer);
    s_search_scroll_layer = NULL;
  }
  prv_destroy_header(&s_search_header_layer, &s_search_status_layer, &s_search_time_layer);
}

static void prv_show_search_window(void) {
  Window *top = window_stack_get_top_window();

  if (!s_search_window) {
    s_search_window = window_create();
    window_set_window_handlers(s_search_window, (WindowHandlers){
      .load = prv_search_window_load,
      .appear = prv_search_window_appear,
      .unload = prv_search_window_unload,
    });
  }

  if (top == s_reader_window) {
    window_stack_pop(false);
    top = window_stack_get_top_window();
  }
  if (top != s_search_window) {
    window_stack_push(s_search_window, true);
  } else {
    if (s_search_status_layer) {
      text_layer_set_text(s_search_status_layer, s_search_query[0] ? s_search_query : "Bible hits");
    }
    prv_search_reload();
  }
}

static void prv_request_search_page(uint16_t offset, uint16_t selection) {
  char payload[BIBBLE_SEARCH_OUTBOX_PAYLOAD_LENGTH];

  if (s_search_loading || !s_search_generation || !s_search_query[0] || offset >= s_search_total) {
    return;
  }
  snprintf(payload, sizeof(payload), "%u|%u|%s", s_search_generation, offset, s_search_query);
  s_search_pending_selection = selection;
  s_search_loading = true;
  if (s_search_status_layer) {
    text_layer_set_text(s_search_status_layer, "Loading hits");
  }
  if (!prv_send_message(BIBBLE_MSG_SEARCH_PAGE_REQUEST, payload)) {
    s_search_loading = false;
  }
}

static void prv_search_move_selection(int delta, bool animated) {
  int next = (int)s_search_selected_index + delta;

  if (s_search_loading || !s_search_hit_count) {
    return;
  }
  if (next < 0) {
    if (s_search_page_offset > 0) {
      uint16_t offset = s_search_page_offset >= BIBBLE_SEARCH_PAGE_SIZE
        ? s_search_page_offset - BIBBLE_SEARCH_PAGE_SIZE
        : 0;
      prv_request_search_page(offset, s_search_page_offset - 1);
    }
    return;
  }
  if (next >= s_search_hit_count) {
    if (s_search_page_offset + s_search_hit_count < s_search_total) {
      uint16_t offset = s_search_page_offset + s_search_hit_count;
      prv_request_search_page(offset, offset);
    }
    return;
  }

  s_search_selected_index = (uint8_t)next;
  if (s_search_list_layer) {
    layer_mark_dirty(s_search_list_layer);
  }
  prv_search_ensure_selected_visible(animated);
}

static void prv_search_select_current(void) {
  BibbleSearchHit *hit;

  if (s_search_loading || s_search_selected_index >= s_search_hit_count) {
    return;
  }
  hit = &s_search_hits[s_search_selected_index];
  if (!hit->valid) {
    return;
  }
  prv_show_reader_window(hit->book, hit->chapter, hit->verse, true);
}

static void prv_scroll_search_by(int dy) {
  Layer *scroll_root;
  GRect bounds;
  GSize content_size;
  GPoint offset;
  int min_y;
  int next_y;

  if (!s_search_scroll_layer || s_search_loading) {
    return;
  }
  scroll_root = scroll_layer_get_layer(s_search_scroll_layer);
  bounds = layer_get_bounds(scroll_root);
  content_size = scroll_layer_get_content_size(s_search_scroll_layer);
  min_y = bounds.size.h - content_size.h;
  if (min_y > 0) {
    min_y = 0;
  }

  offset = scroll_layer_get_content_offset(s_search_scroll_layer);
  next_y = offset.y + dy;
  if (next_y > 0) {
    next_y = 0;
    if (dy > 0 && s_search_page_offset > 0) {
      uint16_t previous_offset = s_search_page_offset >= BIBBLE_SEARCH_PAGE_SIZE
        ? s_search_page_offset - BIBBLE_SEARCH_PAGE_SIZE
        : 0;
      prv_request_search_page(previous_offset, s_search_page_offset - 1);
      return;
    }
  } else if (next_y < min_y) {
    next_y = min_y;
    if (dy < 0 && s_search_page_offset + s_search_hit_count < s_search_total) {
      uint16_t next_offset = s_search_page_offset + s_search_hit_count;
      prv_request_search_page(next_offset, next_offset);
      return;
    }
  }
  scroll_layer_set_content_offset(s_search_scroll_layer,
                                  GPoint(0, prv_clamp_search_offset(next_y)), false);
}

static void prv_set_book_range_for_book(uint8_t book) {
  if (!s_testament_menu) {
    s_book_range_start = 0;
    s_book_range_count = BIBBLE_BOOK_COUNT;
    return;
  }
  // Keep the book list on this book's testament, so backing out of a
  // phone-driven jump lands on a list that contains it.
  if (book < BIBBLE_OLD_TESTAMENT_BOOKS) {
    s_book_range_start = 0;
    s_book_range_count = BIBBLE_OLD_TESTAMENT_BOOKS;
  } else {
    s_book_range_start = BIBBLE_OLD_TESTAMENT_BOOKS;
    s_book_range_count = BIBBLE_BOOK_COUNT - BIBBLE_OLD_TESTAMENT_BOOKS;
  }
}

static void prv_show_chapter_window(uint8_t book, uint8_t chapter) {
  Window *top = window_stack_get_top_window();
  uint8_t chapter_count;

  if (book >= BIBBLE_BOOK_COUNT) {
    return;
  }

  chapter_count = prv_chapter_count(book);
  if (chapter < 1) {
    chapter = 1;
  } else if (chapter > chapter_count) {
    chapter = chapter_count;
  }

  prv_set_book_range_for_book(book);
  s_selected_book = book;
  s_selected_chapter = chapter;
  s_selected_chapter_index = chapter - 1;
  s_selected_verse_index = 0;
  prv_update_status_layers();

  if (!s_chapter_window) {
    s_chapter_window = window_create();
    window_set_window_handlers(s_chapter_window, (WindowHandlers){
      .load = prv_chapter_window_load,
      .appear = prv_chapter_window_appear,
      .unload = prv_chapter_window_unload,
    });
  }

  if (top == s_reader_window) {
    window_stack_pop(false);
    top = window_stack_get_top_window();
  }
  if (top == s_verse_window) {
    window_stack_pop(false);
    top = window_stack_get_top_window();
  }
  if (top != s_chapter_window) {
    window_stack_push(s_chapter_window, true);
  } else {
    prv_grid_reload(BibbleGridKindChapter);
  }
}

static void prv_show_verse_window(uint8_t book, uint8_t chapter, uint8_t verse) {
  Window *top = window_stack_get_top_window();
  uint8_t verse_count;

  if (book >= BIBBLE_BOOK_COUNT || chapter < 1 || chapter > prv_chapter_count(book)) {
    return;
  }

  prv_set_book_range_for_book(book);
  s_selected_book = book;
  s_selected_chapter = chapter;
  s_selected_chapter_index = chapter - 1;
  verse_count = prv_verse_count(book, chapter);
  if (verse < 1) {
    verse = 1;
  } else if (verse > verse_count) {
    verse = verse_count;
  }
  s_selected_verse_index = verse - 1;
  prv_update_status_layers();

  if (!s_verse_window) {
    s_verse_window = window_create();
    window_set_window_handlers(s_verse_window, (WindowHandlers){
      .load = prv_verse_window_load,
      .appear = prv_verse_window_appear,
      .unload = prv_verse_window_unload,
    });
  }

  if (top == s_reader_window) {
    window_stack_pop(false);
    top = window_stack_get_top_window();
  }
  if (top != s_verse_window) {
    window_stack_push(s_verse_window, true);
  } else {
    prv_grid_reload(BibbleGridKindVerse);
  }
}

// Lines arrive pre-paginated using the same bitmap metrics and screen geometry
// as this renderer. Draw each line explicitly so the SDK cannot reflow a page.
static void prv_draw_page_lines(GContext *ctx, GRect bounds, const char *text, int16_t y, int16_t limit) {
  const char *cursor = text;
  int16_t bottom = s_font_size == 14 ? 16 : s_font_size == 18 ? 21 : s_font_size + 4;
  while (*cursor && y + bottom <= limit) {
    if (y + bottom <= 0) {
      const char *skip = strchr(cursor, '\n');
      if (!skip) break;
      cursor = skip + 1;
      y += s_font_size;
      continue;
    }
    char line[128];
    const char *end = strchr(cursor, '\n');
    size_t length = end ? (size_t)(end - cursor) : strlen(cursor);
    if (length >= sizeof(line)) length = sizeof(line) - 1;
    memcpy(line, cursor, length);
    line[length] = '\0';
    int16_t inset = 0;
#if defined(PBL_ROUND)
    int16_t radius = bounds.size.w / 2;
    int16_t top = s_font_size == 14 ? (s_bold_text ? 3 : 4) :
                  s_font_size == 18 ? 6 : s_font_size == 28 && s_bold_text ? 7 : 8;
    int16_t first = abs(prv_header_height() + y + top - radius);
    int16_t last = abs(prv_header_height() + y + bottom - 1 - radius);
    int16_t distance = first > last ? first : last;
    inset = 4;
    while ((radius - inset + 4) * (radius - inset + 4) + distance * distance > radius * radius) inset++;
#endif
    graphics_draw_text(ctx, line, prv_reader_font(),
                       GRect(inset, y, bounds.size.w - inset * 2, bottom),
                       GTextOverflowModeWordWrap, GTextAlignmentLeft, NULL);
    if (!end) break;
    cursor = end + 1;
    y += s_font_size;
  }
}

static void prv_reader_body_update(Layer *layer, GContext *ctx) {
  GRect bounds = layer_get_bounds(layer);
  int16_t bottom = s_font_size == 14 ? 16 : s_font_size == 18 ? 21 : s_font_size + 4;

  graphics_context_set_text_color(ctx, prv_fg());
  if (s_scroll_offset > 0) {
    // Mid-scroll: lines may be cut at either edge, and the next page follows on.
    int16_t next_y = prv_page_height(s_reader_text) - s_scroll_offset;
    int16_t limit = bounds.size.h + bottom;

    prv_draw_page_lines(ctx, bounds, s_reader_text, -s_scroll_offset, limit);
    BibbleCachedPage *next = NULL;
    uint8_t book = s_current_book, chapter = s_current_chapter;
    uint16_t page = s_current_page, page_count = s_page_count;

    // Pages hold whole verses, so one can be a few lines: keep following on.
    while (next_y < bounds.size.h &&
           (next = prv_cache_find_adjacent(book, chapter, page, page_count, 1)) != NULL) {
      prv_draw_page_lines(ctx, bounds, next->text, next_y, limit);
      next_y += prv_page_height(next->text);
      book = next->book;
      chapter = next->chapter;
      page = next->page;
      page_count = next->page_count;
    }
  } else {
    prv_draw_page_lines(ctx, bounds, s_reader_text, 0, bounds.size.h);
  }

  // Auto-scroll progress: a thin bar along the bottom fills until the next page.
  if (s_autoscroll && s_autoscroll_duration_ms) {
    uint32_t elapsed = prv_elapsed_ms(s_autoscroll_start_ms);
    int16_t width;

    if (elapsed > s_autoscroll_duration_ms) {
      elapsed = s_autoscroll_duration_ms;
    }
    width = (int16_t)((bounds.size.w * elapsed) / s_autoscroll_duration_ms);
    graphics_context_set_fill_color(ctx, prv_fg());
    graphics_fill_rect(ctx, GRect(0, bounds.size.h - 2, width, 2), 0, GCornerNone);
  }
}

static void prv_update_reader_layers(bool reset_scroll) {
  if (!s_reader_scroll_layer || !s_reader_body_layer) return;
  GRect bounds = layer_get_bounds(scroll_layer_get_layer(s_reader_scroll_layer));
  layer_set_frame(s_reader_body_layer, GRect(0, 0, bounds.size.w, bounds.size.h));
  scroll_layer_set_content_size(s_reader_scroll_layer, bounds.size);
  scroll_layer_set_content_offset(s_reader_scroll_layer, GPointZero, false);
  layer_mark_dirty(s_reader_body_layer);
  prv_restore_reader_header();
}

static bool prv_replace_reader_body_layer(GSize size) {
  Layer *old_layer = s_reader_body_layer;
  if (!s_reader_scroll_layer) return false;
  Layer *new_layer = layer_create(GRect(0, 0, size.w, size.h));
  if (!new_layer) return false;
  layer_set_update_proc(new_layer, prv_reader_body_update);
  scroll_layer_add_child(s_reader_scroll_layer, new_layer);
  s_reader_body_layer = new_layer;
  if (old_layer) layer_destroy(old_layer);
  return true;
}

static void prv_reader_window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(root);
  GRect body_frame = prv_reader_body_frame_for_bounds(bounds);

  window_set_background_color(window, prv_bg());
  prv_create_header(root, bounds, &s_reader_header_layer, &s_reader_reference_layer, &s_reader_time_layer);

  s_reader_scroll_layer = scroll_layer_create(body_frame);
  scroll_layer_set_shadow_hidden(s_reader_scroll_layer, true);
  layer_set_clips(scroll_layer_get_layer(s_reader_scroll_layer), true);
  scroll_layer_set_callbacks(s_reader_scroll_layer, (ScrollLayerCallbacks) {
    .click_config_provider = prv_reader_click_config_provider,
  });
  scroll_layer_set_click_config_onto_window(s_reader_scroll_layer, window);
  layer_add_child(root, scroll_layer_get_layer(s_reader_scroll_layer));

  prv_replace_reader_body_layer(body_frame.size);

  prv_update_reader_layers(true);
}

static void prv_relayout_grid_window(Window *window, BibbleGridKind kind, Layer *header,
                                     TextLayer *label, TextLayer *time_layer) {
  ScrollLayer *scroll_layer = prv_grid_scroll_layer(kind);
  GRect bounds;
  GRect frame;

  prv_relayout_header(window, header, label, time_layer);
  if (!window || !scroll_layer) {
    return;
  }

  bounds = layer_get_bounds(window_get_root_layer(window));
  frame = prv_grid_frame_for_bounds(bounds);
  layer_set_frame(scroll_layer_get_layer(scroll_layer), frame);
  prv_grid_reload(kind);
}

static void prv_relayout_for_font_profile(void) {
  GRect bounds;
  GRect body_frame;
  GRect search_frame;

  prv_relayout_grid_window(s_book_window, BibbleGridKindBook, s_book_header_layer,
                           s_book_status_layer, s_book_time_layer);
  prv_relayout_grid_window(s_chapter_window, BibbleGridKindChapter, s_chapter_header_layer,
                           s_chapter_status_layer, s_chapter_time_layer);
  prv_relayout_grid_window(s_verse_window, BibbleGridKindVerse, s_verse_header_layer,
                           s_verse_status_layer, s_verse_time_layer);

  prv_relayout_header(s_search_window, s_search_header_layer, s_search_status_layer,
                      s_search_time_layer);
  if (s_search_window && s_search_scroll_layer) {
    bounds = layer_get_bounds(window_get_root_layer(s_search_window));
    search_frame = prv_search_frame_for_bounds(bounds);
    layer_set_frame(scroll_layer_get_layer(s_search_scroll_layer), search_frame);
    prv_search_reload();
  }

  prv_update_status_layers();
  prv_relayout_header(s_reader_window, s_reader_header_layer, s_reader_reference_layer,
                      s_reader_time_layer);
  if (!s_reader_window || !s_reader_scroll_layer || !s_reader_body_layer) {
    return;
  }

  bounds = layer_get_bounds(window_get_root_layer(s_reader_window));
  body_frame = prv_reader_body_frame_for_bounds(bounds);
  layer_set_frame(scroll_layer_get_layer(s_reader_scroll_layer), body_frame);
  scroll_layer_set_content_offset(s_reader_scroll_layer, GPointZero, false);
  prv_replace_reader_body_layer(body_frame.size);
  prv_update_reader_layers(true);
}

static bool prv_valid_font_size(uint8_t font_size) {
  return font_size == 14 || font_size == 18 || font_size == 24 || font_size == 28;
}

static bool prv_parse_font_profile(const char *value, uint8_t *font_size_out, bool *bold_out) {
  uint8_t font_size;

  if (!value || !font_size_out || !bold_out) {
    return false;
  }
  if (strcmp(value, "normal") == 0) {
    *font_size_out = 14;
    *bold_out = false;
    return true;
  }
  if (strcmp(value, "large") == 0) {
    *font_size_out = 18;
    *bold_out = true;
    return true;
  }
  if (strlen(value) != 3 || (value[2] != 'r' && value[2] != 'b')) {
    return false;
  }

  font_size = (uint8_t)atoi(value);
  if (!prv_valid_font_size(font_size)) {
    return false;
  }
  *font_size_out = font_size;
  *bold_out = value[2] == 'b';
  return true;
}

static bool prv_font_profile_matches(uint8_t font_size, bool bold) {
  return font_size == s_font_size && bold == s_bold_text;
}

static void prv_apply_font_profile(const char *value) {
  uint8_t font_size;
  bool bold;
  bool reader_active;
  uint8_t book;
  uint8_t chapter;
  uint8_t verse;

  if (!prv_parse_font_profile(value, &font_size, &bold) ||
      prv_font_profile_matches(font_size, bold)) {
    return;
  }

  reader_active = window_stack_get_top_window() == s_reader_window;
  if (!reader_active && s_reader_window && window_stack_contains_window(s_reader_window)) {
    s_reader_reload_pending = true;
    s_reader_text[0] = '\0';
  }
  book = s_current_book;
  chapter = s_current_chapter;
  verse = s_current_verse;

  prv_remove_queued_prefetch();
  s_prefetch_generation += 1;
  s_prefetch_in_flight = false;
  prv_cancel_page_request();
  prv_cache_clear();

  s_font_size = font_size;
  s_bold_text = bold;
  persist_write_int(BIBBLE_PERSIST_FONT_SIZE, s_font_size);
  persist_write_bool(BIBBLE_PERSIST_FONT_BOLD, s_bold_text);
  prv_relayout_for_font_profile();

  if (reader_active && book < BIBBLE_BOOK_COUNT && chapter >= 1 &&
      chapter <= prv_chapter_count(book)) {
    s_reader_text[0] = '\0';
    s_reader_loading = true;
    prv_update_reader_layers(true);
    prv_set_reader_header_label("Loading");
    prv_schedule_page_request(book, chapter, verse, 0);
  }
}

static void prv_reader_window_unload(Window *window) {
  (void)window;
  s_prefetch_generation += 1;
  s_prefetch_in_flight = false;
  prv_cancel_page_request();
  layer_destroy(s_reader_body_layer);
  scroll_layer_destroy(s_reader_scroll_layer);
  prv_destroy_header(&s_reader_header_layer, &s_reader_reference_layer, &s_reader_time_layer);
  s_reader_body_layer = NULL;
  s_reader_scroll_layer = NULL;
}

static void prv_reader_window_appear(Window *window) {
  (void)window;
  if (!s_reader_reload_pending) {
    return;
  }
  s_reader_reload_pending = false;
  s_reader_text[0] = '\0';
  s_reader_loading = true;
  prv_update_reader_layers(true);
  prv_set_reader_header_label("Loading");
  prv_schedule_page_request(s_current_book, s_current_chapter, s_current_verse, 0);
}

static void prv_reader_window_disappear(Window *window) {
  (void)window;
  prv_autoscroll_stop(false);
  s_prefetch_generation += 1;
  s_prefetch_in_flight = false;
  prv_cancel_page_request();
}

static void prv_show_reader_window(uint8_t book, uint8_t chapter, uint8_t verse, bool request_page) {
  if (book >= BIBBLE_BOOK_COUNT || chapter < 1 || chapter > prv_chapter_count(book)) {
    return;
  }
  if (!verse) {
    verse = 1;
  }

  s_prefetch_generation += 1;
  s_prefetch_in_flight = false;
  prv_invalidate_page_request();

  s_current_book = book;
  s_current_chapter = chapter;
  s_current_verse = verse;
  s_current_page = 1;
  s_page_count = 1;
  prv_format_chapter_reference(s_current_reference, sizeof(s_current_reference), book, chapter);
  s_reader_text[0] = '\0';
  s_reader_loading = request_page;

  if (!s_reader_window) {
    s_reader_window = window_create();
    window_set_window_handlers(s_reader_window, (WindowHandlers){
      .load = prv_reader_window_load,
      .appear = prv_reader_window_appear,
      .disappear = prv_reader_window_disappear,
      .unload = prv_reader_window_unload,
    });
  }

  if (window_stack_get_top_window() != s_reader_window) {
    window_stack_push(s_reader_window, true);
  } else {
    prv_update_reader_layers(true);
  }

  if (request_page) {
    prv_schedule_page_request(book, chapter, verse, 0);
  } else {
    s_reader_loading = true;
    prv_update_reader_layers(true);
  }
}

static void prv_scroll_reader_by(int dy) {
  if (s_reader_loading || !dy) return;
  if (dy > 0) prv_request_previous_page();
  else prv_request_next_page();
}

static void prv_learn_reading_speed(void) {
  uint32_t elapsed;
  size_t chars = strlen(s_reader_text);
  uint32_t sample;

  if (!s_reading_flow || !s_page_shown_ms || chars < 20 || s_reader_loading) {
    return;
  }
  elapsed = prv_elapsed_ms(s_page_shown_ms);
  if (elapsed < 1000 || elapsed > BIBBLE_AUTOSCROLL_MAX_MS) {
    return;
  }
  sample = elapsed / chars;
  if (sample < BIBBLE_MIN_MS_PER_CHAR || sample > BIBBLE_MAX_MS_PER_CHAR) {
    return;
  }
  // Smooth so one quick skim or long pause doesn't swing the pace.
  s_ms_per_char = (uint16_t)((s_ms_per_char * 2 + sample) / 3);
  persist_write_int(BIBBLE_PERSIST_MS_PER_CHAR, s_ms_per_char);
}

// Up while auto-scrolling: read a quarter slower from here on. The new pace is
// kept, and a page turn already under way keeps its progress.
static void prv_autoscroll_slow_down(void) {
  static const uint32_t s_tap[] = { 40 };
  uint32_t pace = s_ms_per_char + s_ms_per_char / 4 + 1;
  uint32_t done_permille = 0;

  if (pace > BIBBLE_MAX_MS_PER_CHAR) {
    pace = BIBBLE_MAX_MS_PER_CHAR;
  }
  if (!s_smooth_scroll && s_autoscroll_duration_ms) {
    uint32_t elapsed = prv_elapsed_ms(s_autoscroll_start_ms);

    if (elapsed > s_autoscroll_duration_ms) {
      elapsed = s_autoscroll_duration_ms;
    }
    done_permille = elapsed * 1000 / s_autoscroll_duration_ms;
  }
  s_ms_per_char = (uint16_t)pace;
  persist_write_int(BIBBLE_PERSIST_MS_PER_CHAR, s_ms_per_char);
  prv_autoscroll_schedule();
  if (done_permille && s_autoscroll_duration_ms && s_autoscroll_timer) {
    uint32_t done = s_autoscroll_duration_ms * done_permille / 1000;

    app_timer_reschedule(s_autoscroll_timer, s_autoscroll_duration_ms - done);
    s_autoscroll_start_ms -= done;
  }
  vibes_enqueue_custom_pattern((VibePattern) { .durations = s_tap, .num_segments = 1 });
}

static void prv_reader_up_handler(ClickRecognizerRef recognizer, void *context) {
  (void)recognizer;
  (void)context;
  if (s_chord_swallow) {
    return;
  }
  if (s_autoscroll) {
    prv_autoscroll_slow_down();
    return;
  }
  s_pending_forward = false;
  if (s_scroll_offset > 0) {
    // Partway through a smooth scroll: back to the top of this page first.
    s_scroll_offset = 0;
    if (s_reader_body_layer) {
      layer_mark_dirty(s_reader_body_layer);
    }
    return;
  }
  prv_scroll_reader_by(42);
}

static void prv_reader_down_handler(ClickRecognizerRef recognizer, void *context) {
  (void)recognizer;
  (void)context;
  if (s_chord_swallow) {
    return;
  }
  // Turning early (also while auto-scrolling) teaches a faster pace.
  prv_learn_reading_speed();
  if (!s_reader_loading) {
    s_pending_forward = true;
  }
  prv_scroll_reader_by(-42);
}

static void prv_select_hold_timer_callback(void *context) {
  (void)context;
  s_select_hold_timer = NULL;
  s_select_hold_fired = true;
  prv_start_dictation();
}

static void prv_select_raw_down_handler(ClickRecognizerRef recognizer, void *context) {
  (void)recognizer;
  (void)context;

  if (s_select_hold_timer) {
    app_timer_cancel(s_select_hold_timer);
  }
  s_select_hold_fired = false;
  s_select_hold_timer = app_timer_register(BIBBLE_SELECT_HOLD_MS, prv_select_hold_timer_callback, NULL);
}

static void prv_grid_select_current(BibbleGridKind kind) {
  uint16_t selected = prv_grid_selected_index(kind);

  if (selected >= prv_grid_item_count(kind)) {
    return;
  }

  switch (kind) {
    case BibbleGridKindBook:
      prv_show_chapter_window((uint8_t)(s_book_range_start + selected), 1);
      break;
    case BibbleGridKindChapter:
      prv_show_verse_window(s_selected_book, (uint8_t)(selected + 1), 1);
      break;
    case BibbleGridKindVerse:
      prv_show_reader_window(s_selected_book, s_selected_chapter, (uint8_t)(selected + 1), true);
      break;
    default:
      break;
  }
}

static void prv_grid_move_selection(BibbleGridKind kind, int delta, bool animated) {
  Layer *grid_layer = prv_grid_content_layer(kind);
  uint16_t count = prv_grid_item_count(kind);
  uint16_t selected = prv_grid_selected_index(kind);
  int next;

  if (!count) {
    return;
  }

  next = (int)selected + delta;
  if (next < 0) {
    next = 0;
  } else if (next >= count) {
    next = count - 1;
  }
  if ((uint16_t)next == selected) {
    return;
  }

  prv_grid_set_selected_index(kind, (uint16_t)next);
  if (grid_layer) {
    layer_mark_dirty(grid_layer);
  }
  prv_grid_ensure_selected_visible(kind, animated);
}

static AppTimer *s_select_click_timer;

static void prv_select_click_expired(void *context) {
  (void)context;
  s_select_click_timer = NULL;
}

static void prv_select_raw_up_handler(ClickRecognizerRef recognizer, void *context) {
  BibbleGridKind kind;

  (void)recognizer;
  (void)context;

  if (s_select_hold_timer) {
    app_timer_cancel(s_select_hold_timer);
    s_select_hold_timer = NULL;
  }
  if (s_select_hold_fired) {
    return;
  }

  if (window_stack_get_top_window() == s_reader_window) {
    if (s_select_click_timer) {
      app_timer_cancel(s_select_click_timer);
      s_select_click_timer = NULL;
      if (s_autoscroll) {
        prv_autoscroll_stop(true);
      } else {
        s_autoscroll = true;
        vibes_short_pulse();
        prv_autoscroll_schedule();
      }
    } else {
      s_select_click_timer = app_timer_register(BIBBLE_DOUBLE_CLICK_MS, prv_select_click_expired, NULL);
    }
    return;
  }

  if (window_stack_get_top_window() == s_search_window) {
    prv_search_select_current();
    return;
  }

  kind = prv_active_grid();
  prv_grid_select_current(kind);
}

// Repeats (150 ms apart) a hold must last at the list edge before the book list
// flips to the other testament.
#define BIBBLE_TESTAMENT_FLIP_REPEATS 4

static bool s_edge_hold_armed;
static bool s_edge_hold_switched;

static void prv_switch_testament(bool to_new) {
  uint8_t book = to_new ? BIBBLE_OLD_TESTAMENT_BOOKS : BIBBLE_OLD_TESTAMENT_BOOKS - 1;

  prv_set_book_range_for_book(book);
  s_selected_book = book;
  prv_update_status_layers();
  prv_grid_reload(BibbleGridKindBook);
  vibes_short_pulse();
}

// Holding down on the last Old Testament book flips to the New Testament, and
// holding up on the first New Testament book flips back. Only a hold that
// starts at the edge counts, so scrolling into the edge stops there.
static bool prv_book_edge_hold(ClickRecognizerRef recognizer, bool down) {
  uint8_t presses = click_number_of_clicks_counted(recognizer);
  bool old = s_book_range_start == 0;
  bool at_edge = down ? (old && s_selected_book == BIBBLE_OLD_TESTAMENT_BOOKS - 1)
                      : (!old && s_selected_book == BIBBLE_OLD_TESTAMENT_BOOKS);

  if (presses <= 1) {
    s_edge_hold_armed = at_edge;
    s_edge_hold_switched = false;
    return at_edge;
  }
  if (!s_edge_hold_armed) {
    return false;
  }
  if (!s_edge_hold_switched && presses >= BIBBLE_TESTAMENT_FLIP_REPEATS) {
    s_edge_hold_switched = true;
    prv_switch_testament(down);
  }
  // Swallow the rest of this hold so it doesn't scroll past the switch.
  return true;
}

static BibbleGridKind s_last_move_kind;
static int s_last_move_delta;

static void prv_grid_move_tracked(BibbleGridKind kind, int delta) {
  uint16_t before = prv_grid_selected_index(kind);

  prv_grid_move_selection(kind, delta, true);
  s_last_move_kind = kind;
  s_last_move_delta = prv_grid_selected_index(kind) != before ? delta : 0;
}

static void prv_grid_up_handler(ClickRecognizerRef recognizer, void *context) {
  BibbleGridKind kind;

  (void)context;
  if (s_chord_swallow) {
    return;
  }

  kind = prv_active_grid();
  if (kind == BibbleGridKindBook && s_testament_menu && prv_book_edge_hold(recognizer, false)) {
    return;
  }
  prv_grid_move_tracked(kind, -1);
}

static void prv_grid_down_handler(ClickRecognizerRef recognizer, void *context) {
  BibbleGridKind kind;

  (void)context;
  if (s_chord_swallow) {
    return;
  }

  kind = prv_active_grid();
  if (kind == BibbleGridKindBook && s_testament_menu && prv_book_edge_hold(recognizer, true)) {
    return;
  }
  prv_grid_move_tracked(kind, 1);
}

static bool s_up_held;
static bool s_down_held;
static bool s_up_armed;
static bool s_down_armed;
static void prv_release_action(bool is_up);
static AppTimer *s_chord_window_timer;

// A held button stops being chord-eligible after BIBBLE_CHORD_WINDOW_MS; this
// also clears a held flag whose release was delivered to another window.
static void prv_chord_window_expired(void *context) {
  (void)context;
  s_chord_window_timer = NULL;
  s_up_held = false;
  s_down_held = false;
}

// Up+down pressed together opens settings. Raw handlers see presses before
// the click handlers, so the chord is caught as the second button goes down.
static void prv_chord_raw_down(ClickRecognizerRef recognizer, void *context) {
  bool is_up = (ButtonId)(uintptr_t)context == BUTTON_ID_UP;
  bool other_held = is_up ? s_down_held : s_up_held;
  BibbleGridKind kind;

  (void)recognizer;
  if (is_up) {
    s_up_held = true;
    s_up_armed = true;
  } else {
    s_down_held = true;
    s_down_armed = true;
  }
  if (!other_held) {
    if (s_chord_window_timer) {
      app_timer_reschedule(s_chord_window_timer, BIBBLE_CHORD_WINDOW_MS);
    } else {
      s_chord_window_timer = app_timer_register(BIBBLE_CHORD_WINDOW_MS, prv_chord_window_expired, NULL);
    }
    return;
  }

  s_up_held = false;
  s_down_held = false;
  s_up_armed = false;
  s_down_armed = false;
  s_chord_swallow = true;
  // Repeating grid clicks act on press, so undo the first button's move.
  kind = prv_active_grid();
  // The other button is still within its chord window, so its move was its
  // own press moments ago.
  if (kind != BibbleGridKindNone && kind == s_last_move_kind && s_last_move_delta) {
    prv_grid_move_selection(kind, -s_last_move_delta, false);
    s_last_move_delta = 0;
  }
  prv_show_settings_window();
}

// Reader and testament act on release, so a button that turns out to be
// half of a chord never acts on its own.
static void prv_chord_raw_up(ClickRecognizerRef recognizer, void *context) {
  bool is_up = (ButtonId)(uintptr_t)context == BUTTON_ID_UP;
  bool armed = is_up ? s_up_armed : s_down_armed;

  (void)recognizer;
  if (is_up) {
    s_up_held = false;
    s_up_armed = false;
  } else {
    s_down_held = false;
    s_down_armed = false;
  }
  if (armed && !s_chord_swallow) {
    prv_release_action(is_up);
  }
}

// The testament menu can be turned on while the book list is the bottom
// window; backing out of the list then brings the menu up in its place.
static void prv_grid_back_handler(ClickRecognizerRef recognizer, void *context) {
  (void)recognizer;
  (void)context;
  if (window_stack_get_top_window() == s_book_window && s_testament_menu &&
      !window_stack_contains_window(s_testament_window)) {
    window_stack_push(s_testament_window, true);
    window_stack_remove(s_book_window, false);
    return;
  }
  window_stack_pop(true);
}

static void prv_grid_click_config_provider(void *context) {
  (void)context;
  window_single_click_subscribe(BUTTON_ID_BACK, prv_grid_back_handler);
  window_single_repeating_click_subscribe(BUTTON_ID_UP, 150, prv_grid_up_handler);
  window_single_repeating_click_subscribe(BUTTON_ID_DOWN, 150, prv_grid_down_handler);
  window_raw_click_subscribe(BUTTON_ID_UP, prv_chord_raw_down, prv_chord_raw_up, (void *)BUTTON_ID_UP);
  window_raw_click_subscribe(BUTTON_ID_DOWN, prv_chord_raw_down, prv_chord_raw_up, (void *)BUTTON_ID_DOWN);
  window_raw_click_subscribe(BUTTON_ID_SELECT, prv_select_raw_down_handler, prv_select_raw_up_handler, NULL);
}

static void prv_reader_click_config_provider(void *context) {
  (void)context;
  // Pages turn on release (see prv_chord_raw_up), so an up+down chord opens
  // settings without turning a page first.
  window_raw_click_subscribe(BUTTON_ID_UP, prv_chord_raw_down, prv_chord_raw_up, (void *)BUTTON_ID_UP);
  window_raw_click_subscribe(BUTTON_ID_DOWN, prv_chord_raw_down, prv_chord_raw_up, (void *)BUTTON_ID_DOWN);
  window_raw_click_subscribe(BUTTON_ID_SELECT, prv_select_raw_down_handler, prv_select_raw_up_handler, NULL);
}

static void prv_search_up_handler(ClickRecognizerRef recognizer, void *context) {
  (void)recognizer;
  (void)context;
  prv_search_move_selection(-1, true);
}

static void prv_search_down_handler(ClickRecognizerRef recognizer, void *context) {
  (void)recognizer;
  (void)context;
  prv_search_move_selection(1, true);
}

static void prv_search_click_config_provider(void *context) {
  (void)context;
  window_single_repeating_click_subscribe(BUTTON_ID_UP, 150, prv_search_up_handler);
  window_single_repeating_click_subscribe(BUTTON_ID_DOWN, 150, prv_search_down_handler);
  window_raw_click_subscribe(BUTTON_ID_SELECT, prv_select_raw_down_handler, prv_select_raw_up_handler, NULL);
}

#if defined(PBL_MICROPHONE)
static const char *prv_dictation_status_text(DictationSessionStatus status) {
  switch (status) {
    case DictationSessionStatusFailureTranscriptionRejected:
      return "Dictation canceled";
    case DictationSessionStatusFailureNoSpeechDetected:
      return "No speech detected";
    case DictationSessionStatusFailureConnectivityError:
      return "Voice connection failed";
    case DictationSessionStatusFailureDisabled:
      return "Voice disabled";
    default:
      return "Voice input failed";
  }
}

static void prv_dictation_callback(DictationSession *session, DictationSessionStatus status, char *transcription,
                                   void *context) {
  char clean_text[BIBBLE_DICTATION_LENGTH];
  char payload[BIBBLE_SEARCH_OUTBOX_PAYLOAD_LENGTH];

  (void)session;
  (void)context;

  if (status != DictationSessionStatusSuccess || !transcription || !transcription[0]) {
    prv_set_status(prv_dictation_status_text(status));
    prv_set_reader_header_label(s_status);
    return;
  }

  prv_copy_payload_field(clean_text, sizeof(clean_text), transcription);
  s_search_generation += 1;
  if (!s_search_generation) {
    s_search_generation = 1;
  }
  prv_copy_string(s_search_query, sizeof(s_search_query), clean_text);
  s_search_loading = false;
  s_search_pending_selection = 0;
  snprintf(payload, sizeof(payload), "%u|%s", s_search_generation, clean_text);
  prv_set_status(clean_text);
  prv_set_reader_header_label("Parsing");
  prv_send_message(BIBBLE_MSG_DICTATION_LOOKUP, payload);
}
#endif

static void prv_start_dictation(void) {
#if defined(PBL_MICROPHONE)
  if (!s_dictation_session) {
    prv_set_status("Voice unavailable");
    prv_set_reader_header_label(s_status);
    return;
  }
  prv_set_status("Listening");
  prv_set_reader_header_label("Listening");
  if (dictation_session_start(s_dictation_session) != DictationSessionStatusSuccess) {
    prv_set_status("Voice unavailable");
    prv_set_reader_header_label(s_status);
  }
#else
  prv_set_status("No microphone");
  prv_set_reader_header_label(s_status);
#endif
}

static void prv_handle_page(const char *payload) {
  char *buffer = s_payload_buffer;
  char *cursor = buffer;
  BibbleCachedPage *entry;
  uint16_t generation;
  uint8_t response_font_size;
  bool response_bold;
  uint8_t book;
  uint8_t chapter;
  uint8_t verse;
  uint16_t page;
  uint16_t page_count;
  const char *text;
  bool should_apply;

  prv_copy_string(buffer, BIBBLE_PAYLOAD_LENGTH, payload);
  generation = (uint16_t)atoi(prv_next_field(&cursor));
  if (!prv_parse_font_profile(prv_next_field(&cursor), &response_font_size, &response_bold) ||
      !prv_font_profile_matches(response_font_size, response_bold)) {
    return;
  }
  book = (uint8_t)atoi(prv_next_field(&cursor));
  chapter = (uint8_t)atoi(prv_next_field(&cursor));
  verse = (uint8_t)atoi(prv_next_field(&cursor));
  page = (uint16_t)atoi(prv_next_field(&cursor));
  page_count = (uint16_t)atoi(prv_next_field(&cursor));
  text = prv_next_field(&cursor);

  if (book >= BIBBLE_BOOK_COUNT || chapter < 1 || chapter > prv_chapter_count(book)) {
    return;
  }
  should_apply = window_stack_get_top_window() == s_reader_window && s_reader_loading;
  if (generation) {
    should_apply = should_apply && generation == s_page_request_generation;
  } else {
    should_apply = should_apply && book == s_current_book && chapter == s_current_chapter &&
                   verse == s_current_verse;
  }
  if (!should_apply) {
    return;
  }
  entry = prv_cache_store(book, chapter, verse, page, page_count, text);
  prv_cancel_page_response_timer();
  prv_apply_cached_page(entry);
}

static void prv_handle_prefetch_page(const char *payload) {
  char *buffer = s_payload_buffer;
  char *cursor = buffer;
  BibbleCachedPage *entry;
  BibblePageCursor *prefetch_cursor;
  uint16_t generation;
  uint8_t response_font_size;
  bool response_bold;
  uint8_t book;
  uint8_t chapter;
  uint8_t verse;
  uint16_t page;
  uint16_t page_count;
  const char *text;

  prv_copy_string(buffer, BIBBLE_PAYLOAD_LENGTH, payload);
  generation = (uint16_t)atoi(prv_next_field(&cursor));
  if (!prv_parse_font_profile(prv_next_field(&cursor), &response_font_size, &response_bold) ||
      !prv_font_profile_matches(response_font_size, response_bold)) {
    return;
  }
  book = (uint8_t)atoi(prv_next_field(&cursor));
  chapter = (uint8_t)atoi(prv_next_field(&cursor));
  verse = (uint8_t)atoi(prv_next_field(&cursor));
  page = (uint16_t)atoi(prv_next_field(&cursor));
  page_count = (uint16_t)atoi(prv_next_field(&cursor));
  text = prv_next_field(&cursor);

  if (book >= BIBBLE_BOOK_COUNT || chapter < 1 || chapter > prv_chapter_count(book)) {
    return;
  }

  if (generation != s_prefetch_generation || !s_prefetch_in_flight ||
      s_prefetch_step >= BIBBLE_PREFETCH_STEP_COUNT) {
    return;
  }

  entry = prv_cache_store(book, chapter, verse, page, page_count, text);
  if (!entry) {
    return;
  }

  prefetch_cursor = s_prefetch_direction > 0 ? &s_prefetch_forward_cursor : &s_prefetch_backward_cursor;
  prv_set_cursor_from_page(prefetch_cursor, entry);
  s_prefetch_in_flight = false;
  s_prefetch_step += 1;
  prv_continue_prefetch();
}

static void prv_handle_search_results(const char *payload) {
  char *buffer = s_payload_buffer;
  char *cursor = buffer;
  BibbleSearchHit parsed_hits[BIBBLE_SEARCH_PAGE_SIZE];
  uint16_t generation;
  uint16_t offset;
  uint16_t total;
  uint8_t count;
  uint8_t index;
  bool paged_from_results = s_search_loading;
  bool results_were_visible = window_stack_get_top_window() == s_search_window;

  memset(parsed_hits, 0, sizeof(parsed_hits));
  prv_copy_string(buffer, BIBBLE_PAYLOAD_LENGTH, payload);
  generation = (uint16_t)atoi(prv_next_field(&cursor));
  offset = (uint16_t)atoi(prv_next_field(&cursor));
  total = (uint16_t)atoi(prv_next_field(&cursor));
  count = (uint8_t)atoi(prv_next_field(&cursor));

  if (generation != s_search_generation || count > BIBBLE_SEARCH_PAGE_SIZE ||
      count > total || (count && (offset >= total || offset + count > total))) {
    return;
  }

  for (index = 0; index < count; index += 1) {
    BibbleSearchHit *hit = &parsed_hits[index];
    hit->book = (uint8_t)atoi(prv_next_field(&cursor));
    hit->chapter = (uint8_t)atoi(prv_next_field(&cursor));
    hit->verse = (uint8_t)atoi(prv_next_field(&cursor));
    prv_copy_string(hit->excerpt, sizeof(hit->excerpt), prv_next_field(&cursor));
    if (hit->book >= BIBBLE_BOOK_COUNT || hit->chapter < 1 ||
        hit->chapter > prv_chapter_count(hit->book) || hit->verse < 1 ||
        hit->verse > prv_verse_count(hit->book, hit->chapter)) {
      s_search_loading = false;
      prv_set_status("Bad search results");
      return;
    }
    hit->valid = true;
  }

  memset(s_search_hits, 0, sizeof(s_search_hits));
  memcpy(s_search_hits, parsed_hits, sizeof(parsed_hits));
  s_search_page_offset = offset;
  s_search_total = total;
  s_search_hit_count = count;
  s_search_loading = false;

  if (!total || !count) {
    s_search_selected_index = 0;
    prv_set_status("No Bible hits");
    prv_set_reader_header_label(s_status);
    if (paged_from_results && !results_were_visible) {
      return;
    }
    prv_show_search_window();
    return;
  }

  if (s_search_pending_selection >= offset &&
      s_search_pending_selection < offset + count) {
    s_search_selected_index = (uint8_t)(s_search_pending_selection - offset);
  } else {
    s_search_selected_index = 0;
  }
  if (paged_from_results && !results_were_visible) {
    return;
  }
  prv_show_search_window();
}

static void prv_handle_navigate(const char *payload) {
  char *buffer = s_payload_buffer;
  char *cursor = buffer;
  uint8_t book;
  uint8_t chapter;
  uint8_t verse;
  const char *reference;

  prv_copy_string(buffer, BIBBLE_PAYLOAD_LENGTH, payload);
  book = (uint8_t)atoi(prv_next_field(&cursor));
  chapter = (uint8_t)atoi(prv_next_field(&cursor));
  verse = (uint8_t)atoi(prv_next_field(&cursor));
  reference = prv_next_field(&cursor);

  if (book >= BIBBLE_BOOK_COUNT) {
    return;
  }
  if (window_stack_get_top_window() == s_search_window) {
    window_stack_pop(false);
  }
  prv_set_status(reference && reference[0] ? reference : BIBBLE_BOOK_NAMES[book]);

  if (!chapter) {
    prv_show_chapter_window(book, 1);
    return;
  }

  prv_show_reader_window(book, chapter, verse ? verse : 1, false);
}

static void prv_inbox_received(DictionaryIterator *iter, void *context) {
  Tuple *type_tuple = dict_find(iter, MESSAGE_KEY_MessageType);
  Tuple *payload_tuple = dict_find(iter, MESSAGE_KEY_Payload);
  const char *type = type_tuple ? type_tuple->value->cstring : "";
  const char *payload = payload_tuple ? payload_tuple->value->cstring : "";

  (void)context;

  if (strcmp(type, BIBBLE_MSG_STATUS) == 0) {
    if (payload[0] && strcmp(payload, "Select a book") != 0) {
      prv_set_status(payload);
    } else {
      prv_update_status_layers();
    }
  } else if (strcmp(type, BIBBLE_MSG_PAGE) == 0) {
    prv_handle_page(payload);
  } else if (strcmp(type, BIBBLE_MSG_PREFETCH_PAGE) == 0) {
    prv_handle_prefetch_page(payload);
  } else if (strcmp(type, BIBBLE_MSG_SEARCH_RESULTS) == 0) {
    prv_handle_search_results(payload);
  } else if (strcmp(type, BIBBLE_MSG_SETTINGS) == 0) {
    prv_apply_font_profile(payload);
  } else if (strcmp(type, BIBBLE_MSG_NAVIGATE) == 0) {
    prv_handle_navigate(payload);
  } else if (strcmp(type, BIBBLE_MSG_ERROR) == 0) {
    prv_cancel_page_response_timer();
    s_reader_loading = false;
    s_search_loading = false;
    prv_set_status(payload[0] ? payload : "Error");
    prv_set_reader_header_label(s_status);
  }
}

static void prv_inbox_dropped(AppMessageResult reason, void *context) {
  (void)reason;
  (void)context;
  prv_cancel_page_response_timer();
  s_reader_loading = false;
  s_search_loading = false;
  prv_set_status("Phone message dropped");
  prv_set_reader_header_label(s_status);
}

static void prv_outbox_sent(DictionaryIterator *iter, void *context) {
  (void)iter;
  (void)context;
  prv_finish_outbox_message(true);
}

static void prv_outbox_failed(DictionaryIterator *iter, AppMessageResult reason, void *context) {
  (void)iter;
  (void)reason;
  (void)context;
  prv_finish_outbox_message(false);
}

static BibbleGridKind prv_active_grid(void) {
  Window *top = window_stack_get_top_window();
  if (top == s_verse_window) {
    return BibbleGridKindVerse;
  }
  if (top == s_chapter_window) {
    return BibbleGridKindChapter;
  }
  if (top == s_book_window) {
    return BibbleGridKindBook;
  }
  return BibbleGridKindNone;
}

static void prv_scroll_grid_by(BibbleGridKind kind, int dy) {
  ScrollLayer *scroll_layer = prv_grid_scroll_layer(kind);
  GPoint offset;
  int next_y;

  if (!scroll_layer) {
    return;
  }

  offset = scroll_layer_get_content_offset(scroll_layer);
  next_y = prv_clamp_grid_offset(kind, offset.y + dy);
  scroll_layer_set_content_offset(scroll_layer, GPoint(0, next_y), false);
}

static bool prv_grid_index_from_touch(BibbleGridKind kind, int x, int y, uint16_t *index_out) {
  ScrollLayer *scroll_layer = prv_grid_scroll_layer(kind);
  Layer *scroll_root;
  GRect frame;
  GRect bounds;
  GPoint offset;
  GPoint point = GPoint(x, y);
  int content_x;
  int content_y;
  int col;
  int row;
  uint16_t index;

  if (!scroll_layer || !index_out) {
    return false;
  }

  scroll_root = scroll_layer_get_layer(scroll_layer);
  frame = layer_get_frame(scroll_root);
  bounds = layer_get_bounds(scroll_root);
  if (!grect_contains_point(&frame, &point)) {
    return false;
  }

  offset = scroll_layer_get_content_offset(scroll_layer);
  content_x = x - frame.origin.x;
  content_y = y - frame.origin.y - offset.y;
  if (content_x < 0 || content_x >= bounds.size.w || content_y < 0) {
    return false;
  }

  col = (content_x * prv_grid_columns(kind)) / bounds.size.w;
  row = content_y / prv_grid_cell_height();
  index = (uint16_t)(row * prv_grid_columns(kind) + col);
  if (index >= prv_grid_item_count(kind)) {
    return false;
  }

  *index_out = index;
  return true;
}

static void prv_handle_grid_touch_tap(BibbleGridKind kind, int x, int y) {
  Layer *grid_layer = prv_grid_content_layer(kind);
  uint16_t index;

  if (!prv_grid_index_from_touch(kind, x, y, &index)) {
    return;
  }

  prv_grid_set_selected_index(kind, index);
  if (grid_layer) {
    layer_mark_dirty(grid_layer);
  }
  prv_grid_select_current(kind);
}

static bool prv_search_index_from_touch(int x, int y, uint8_t *index_out) {
  Layer *scroll_root;
  GRect frame;
  GRect bounds;
  GPoint offset;
  GPoint point = GPoint(x, y);
  int content_y;
  uint8_t index;

  if (!s_search_scroll_layer || !index_out) {
    return false;
  }
  scroll_root = scroll_layer_get_layer(s_search_scroll_layer);
  frame = layer_get_frame(scroll_root);
  bounds = layer_get_bounds(scroll_root);
  if (!grect_contains_point(&frame, &point)) {
    return false;
  }
  offset = scroll_layer_get_content_offset(s_search_scroll_layer);
  content_y = y - frame.origin.y - offset.y;
  if (x < frame.origin.x || x >= frame.origin.x + bounds.size.w || content_y < 0) {
    return false;
  }
  index = (uint8_t)(content_y / BIBBLE_SEARCH_ROW_HEIGHT);
  if (index >= s_search_hit_count) {
    return false;
  }
  *index_out = index;
  return true;
}

static void prv_handle_search_touch_tap(int x, int y) {
  uint8_t index;

  if (!prv_search_index_from_touch(x, y, &index)) {
    return;
  }
  s_search_selected_index = index;
  if (s_search_list_layer) {
    layer_mark_dirty(s_search_list_layer);
  }
  prv_search_select_current();
}

static void prv_touch_handler(const TouchEvent *event, void *context) {
  int dx;
  int dy;
  BibbleGridKind grid_kind;
  bool reader_active;
  bool search_active;

  (void)context;

  if (!event) {
    return;
  }

  reader_active = window_stack_get_top_window() == s_reader_window && s_reader_scroll_layer;
  search_active = window_stack_get_top_window() == s_search_window && s_search_scroll_layer;
  grid_kind = (reader_active || search_active) ? BibbleGridKindNone : prv_active_grid();

  switch (event->type) {
    case TouchEvent_Touchdown:
      s_touch_down = true;
      s_touch_dragged = false;
      s_touch_down_x = event->x;
      s_touch_down_y = event->y;
      s_touch_last_y = event->y;
      break;

    case TouchEvent_PositionUpdate:
      if (!s_touch_down) {
        break;
      }
      if (prv_iabs(event->x - s_touch_down_x) > BIBBLE_TOUCH_TAP_MAX_PX ||
          prv_iabs(event->y - s_touch_down_y) > BIBBLE_TOUCH_TAP_MAX_PX) {
        s_touch_dragged = true;
      }
      if (reader_active) {
        // A completed swipe advances one screen; movement updates must not
        // consume multiple cached pages during the same gesture.
      } else if (search_active) {
        dy = event->y - s_touch_last_y;
        if (dy != 0) {
          prv_scroll_search_by(dy);
        }
      } else if (grid_kind != BibbleGridKindNone) {
        dy = event->y - s_touch_last_y;
        if (dy != 0) {
          prv_scroll_grid_by(grid_kind, dy);
        }
      }
      s_touch_last_y = event->y;
      break;

    case TouchEvent_Liftoff:
      if (!s_touch_down) {
        break;
      }
      s_touch_down = false;
      dx = event->x - s_touch_down_x;
      dy = event->y - s_touch_down_y;

      if (window_stack_get_top_window() == s_testament_window) {
        if (prv_iabs(dx) < BIBBLE_TOUCH_TAP_MAX_PX && prv_iabs(dy) < BIBBLE_TOUCH_TAP_MAX_PX) {
          prv_testament_touch_tap(s_touch_down_x, s_touch_down_y);
        }
        break;
      }

      if (reader_active) {
        if (prv_iabs(dx) > BIBBLE_TOUCH_SWIPE_MIN_PX && prv_iabs(dx) > prv_iabs(dy) && dx > 0) {
          window_stack_pop(true);
        } else if (prv_iabs(dy) > BIBBLE_TOUCH_SWIPE_MIN_PX && prv_iabs(dy) > prv_iabs(dx)) {
          prv_scroll_reader_by(dy);
        }
        break;
      }

      if (search_active) {
        if (prv_iabs(dx) > BIBBLE_TOUCH_SWIPE_MIN_PX && prv_iabs(dx) > prv_iabs(dy) && dx > 0) {
          window_stack_pop(true);
        } else if (prv_iabs(dx) < BIBBLE_TOUCH_TAP_MAX_PX &&
                   prv_iabs(dy) < BIBBLE_TOUCH_TAP_MAX_PX) {
          prv_handle_search_touch_tap(s_touch_down_x, s_touch_down_y);
        } else if (!s_touch_dragged && prv_iabs(dy) > BIBBLE_TOUCH_SWIPE_MIN_PX) {
          prv_scroll_search_by(dy);
        }
        break;
      }

      if (grid_kind == BibbleGridKindNone) {
        break;
      }
      if (prv_iabs(dx) < BIBBLE_TOUCH_TAP_MAX_PX && prv_iabs(dy) < BIBBLE_TOUCH_TAP_MAX_PX) {
        prv_handle_grid_touch_tap(grid_kind, s_touch_down_x, s_touch_down_y);
      } else if (!s_touch_dragged && prv_iabs(dy) > BIBBLE_TOUCH_SWIPE_MIN_PX && prv_iabs(dy) > prv_iabs(dx)) {
        prv_grid_move_selection(grid_kind, dy > 0 ? -1 : 1, true);
      }
      break;

    default:
      break;
  }
}

static const char *const BIBBLE_TESTAMENT_TITLES[2] = { "Old Testament", "New Testament" };

static uint16_t prv_testament_num_rows(MenuLayer *menu_layer, uint16_t section_index, void *context) {
  (void)menu_layer;
  (void)section_index;
  (void)context;
  return 2;
}

// Fixed row height, so a tap can be mapped to its row.
#define BIBBLE_TESTAMENT_ROW_HEIGHT PBL_IF_ROUND_ELSE(60, 44)

static int16_t prv_testament_cell_height(MenuLayer *menu_layer, MenuIndex *cell_index, void *context) {
  (void)menu_layer;
  (void)cell_index;
  (void)context;
  return BIBBLE_TESTAMENT_ROW_HEIGHT;
}

static void prv_open_testament(bool new_testament, bool at_last_book);

static void prv_testament_touch_tap(int x, int y) {
  GRect frame;
  GPoint offset;
  int row;

  (void)x;
  if (!s_testament_menu_layer) {
    return;
  }
  frame = layer_get_frame(menu_layer_get_layer(s_testament_menu_layer));
  offset = scroll_layer_get_content_offset(menu_layer_get_scroll_layer(s_testament_menu_layer));
  if (y < frame.origin.y) {
    return;
  }
#if defined(PBL_ROUND)
  // Round menus keep the selected row centred; count rows away from it.
  (void)offset;
  {
    int top = frame.origin.y + frame.size.h / 2 - BIBBLE_TESTAMENT_ROW_HEIGHT / 2;
    int delta = y >= top ? (y - top) / BIBBLE_TESTAMENT_ROW_HEIGHT
                         : -((top - y + BIBBLE_TESTAMENT_ROW_HEIGHT - 1) / BIBBLE_TESTAMENT_ROW_HEIGHT);
    row = menu_layer_get_selected_index(s_testament_menu_layer).row + delta;
  }
#else
  row = (y - frame.origin.y - offset.y) / BIBBLE_TESTAMENT_ROW_HEIGHT;
#endif
  if (row < 0 || row > 1) {
    return;
  }
  menu_layer_set_selected_index(s_testament_menu_layer, (MenuIndex) { .section = 0, .row = row },
                                MenuRowAlignCenter, false);
  prv_open_testament(row == 1, false);
}

static void prv_testament_draw_row(GContext *ctx, const Layer *cell_layer, MenuIndex *cell_index,
                                   void *context) {
  (void)context;
  menu_cell_basic_draw(ctx, cell_layer, BIBBLE_TESTAMENT_TITLES[cell_index->row],
                       cell_index->row == 0 ? "Genesis - Malachi" : "Matthew - Revelation", NULL);
}

static void prv_open_testament(bool new_testament, bool at_last_book) {
  uint8_t book;

  if (new_testament) {
    book = at_last_book ? BIBBLE_BOOK_COUNT - 1 : BIBBLE_OLD_TESTAMENT_BOOKS;
  } else {
    book = at_last_book ? BIBBLE_OLD_TESTAMENT_BOOKS - 1 : 0;
  }
  prv_set_book_range_for_book(book);
  s_selected_book = book;
  window_stack_push(s_book_window, true);
}

static void prv_testament_select(MenuLayer *menu_layer, MenuIndex *cell_index, void *context) {
  (void)menu_layer;
  (void)context;
  prv_open_testament(cell_index->row == 1, false);
}

static void prv_testament_long_select(MenuLayer *menu_layer, MenuIndex *cell_index, void *context) {
  (void)menu_layer;
  (void)cell_index;
  (void)context;
  prv_start_dictation();
}

static void prv_testament_open_selected(void) {
  MenuIndex index = menu_layer_get_selected_index(s_testament_menu_layer);
  prv_testament_select(s_testament_menu_layer, &index, NULL);
}

// Up on the top row (Old) or down on the bottom row (New) opens it at its last
// book (Malachi / Revelation); select opens at the first book.
static void prv_testament_up_handler(ClickRecognizerRef recognizer, void *context) {
  (void)recognizer;
  (void)context;
  if (s_chord_swallow) {
    return;
  }
  if (menu_layer_get_selected_index(s_testament_menu_layer).row == 0) {
    prv_open_testament(false, true);
  } else {
    menu_layer_set_selected_next(s_testament_menu_layer, true, MenuRowAlignCenter, true);
  }
}

static void prv_testament_down_handler(ClickRecognizerRef recognizer, void *context) {
  (void)recognizer;
  (void)context;
  if (s_chord_swallow) {
    return;
  }
  if (menu_layer_get_selected_index(s_testament_menu_layer).row == 1) {
    prv_open_testament(true, true);
  } else {
    menu_layer_set_selected_next(s_testament_menu_layer, false, MenuRowAlignCenter, true);
  }
}

static void prv_testament_select_handler(ClickRecognizerRef recognizer, void *context) {
  (void)recognizer;
  (void)context;
  prv_testament_open_selected();
}

static void prv_testament_long_select_handler(ClickRecognizerRef recognizer, void *context) {
  (void)recognizer;
  (void)context;
  prv_start_dictation();
}

static void prv_testament_click_config_provider(void *context) {
  (void)context;
  window_raw_click_subscribe(BUTTON_ID_UP, prv_chord_raw_down, prv_chord_raw_up, (void *)BUTTON_ID_UP);
  window_raw_click_subscribe(BUTTON_ID_DOWN, prv_chord_raw_down, prv_chord_raw_up, (void *)BUTTON_ID_DOWN);
  window_single_click_subscribe(BUTTON_ID_SELECT, prv_testament_select_handler);
  window_long_click_subscribe(BUTTON_ID_SELECT, BIBBLE_SELECT_HOLD_MS, prv_testament_long_select_handler, NULL);
}

static void prv_testament_window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(root);

  window_set_background_color(window, prv_bg());
  s_testament_status_bar = status_bar_layer_create();
  layer_add_child(root, status_bar_layer_get_layer(s_testament_status_bar));

  s_testament_menu_layer = menu_layer_create(
    GRect(0, STATUS_BAR_LAYER_HEIGHT, bounds.size.w, bounds.size.h - STATUS_BAR_LAYER_HEIGHT));
  status_bar_layer_set_colors(s_testament_status_bar, prv_bg(), prv_fg());
  menu_layer_set_normal_colors(s_testament_menu_layer, prv_bg(), prv_fg());
  menu_layer_set_highlight_colors(s_testament_menu_layer, prv_fg(), prv_bg());
  menu_layer_set_callbacks(s_testament_menu_layer, NULL, (MenuLayerCallbacks){
    .get_num_rows = prv_testament_num_rows,
    .get_cell_height = prv_testament_cell_height,
    .draw_row = prv_testament_draw_row,
    .select_click = prv_testament_select,
    .select_long_click = prv_testament_long_select,
  });
  window_set_click_config_provider(window, prv_testament_click_config_provider);
  layer_add_child(root, menu_layer_get_layer(s_testament_menu_layer));
}

static void prv_testament_window_unload(Window *window) {
  (void)window;
  menu_layer_destroy(s_testament_menu_layer);
  s_testament_menu_layer = NULL;
  status_bar_layer_destroy(s_testament_status_bar);
  s_testament_status_bar = NULL;
}

static void prv_release_action(bool is_up) {
  Window *top = window_stack_get_top_window();

  if (top == s_reader_window) {
    if (is_up) {
      prv_reader_up_handler(NULL, NULL);
    } else {
      prv_reader_down_handler(NULL, NULL);
    }
  } else if (top == s_testament_window) {
    if (is_up) {
      prv_testament_up_handler(NULL, NULL);
    } else {
      prv_testament_down_handler(NULL, NULL);
    }
  }
}

static Window *s_settings_window;
static MenuLayer *s_settings_menu_layer;
static StatusBarLayer *s_settings_status_bar;

static void prv_theme_window(Window *window) {
  if (window) {
    window_set_background_color(window, prv_bg());
    layer_mark_dirty(window_get_root_layer(window));
  }
}

static void prv_theme_text(TextLayer *layer) {
  if (layer) {
    text_layer_set_text_color(layer, prv_fg());
  }
}

static void prv_theme_menu(MenuLayer *menu, StatusBarLayer *bar) {
  if (bar) {
    status_bar_layer_set_colors(bar, prv_bg(), prv_fg());
  }
  if (menu) {
    menu_layer_set_normal_colors(menu, prv_bg(), prv_fg());
    menu_layer_set_highlight_colors(menu, prv_fg(), prv_bg());
    layer_mark_dirty(menu_layer_get_layer(menu));
  }
}

static void prv_apply_theme(void) {
  prv_theme_window(s_book_window);
  prv_theme_window(s_chapter_window);
  prv_theme_window(s_verse_window);
  prv_theme_window(s_reader_window);
  prv_theme_window(s_search_window);
  prv_theme_window(s_settings_window);
  prv_theme_text(s_book_status_layer);
  prv_theme_text(s_book_time_layer);
  prv_theme_text(s_chapter_status_layer);
  prv_theme_text(s_chapter_time_layer);
  prv_theme_text(s_verse_status_layer);
  prv_theme_text(s_verse_time_layer);
  prv_theme_text(s_reader_reference_layer);
  prv_theme_text(s_reader_time_layer);
  prv_theme_text(s_search_status_layer);
  prv_theme_text(s_search_time_layer);
  prv_theme_menu(s_settings_menu_layer, s_settings_status_bar);
  prv_theme_window(s_testament_window);
  prv_theme_menu(s_testament_menu_layer, s_testament_status_bar);
}

static uint16_t prv_settings_num_rows(MenuLayer *menu_layer, uint16_t section_index, void *context) {
  (void)menu_layer;
  (void)section_index;
  (void)context;
  return 4;
}

static void prv_settings_draw_row(GContext *ctx, const Layer *cell_layer, MenuIndex *cell_index,
                                  void *context) {
  static char s_size_text[12];

  (void)context;
  if (cell_index->row == 0) {
    menu_cell_basic_draw(ctx, cell_layer, "Theme", s_dark_theme ? "Dark" : "Light", NULL);
  } else if (cell_index->row == 1) {
    snprintf(s_size_text, sizeof(s_size_text), "%u", (unsigned int)s_font_size);
    menu_cell_basic_draw(ctx, cell_layer, "Text size", s_size_text, NULL);
  } else if (cell_index->row == 2) {
    menu_cell_basic_draw(ctx, cell_layer, "Auto-scroll", s_smooth_scroll ? "Smooth" : "Page turn", NULL);
  } else {
    menu_cell_basic_draw(ctx, cell_layer, "Book list", s_testament_menu ? "By testament" : "Grid", NULL);
  }
}

static void prv_settings_window_load(Window *window);
static void prv_settings_window_unload(Window *window);

static void prv_toggle_testament_menu(void) {
  MenuIndex selected = menu_layer_get_selected_index(s_settings_menu_layer);

  s_testament_menu = !s_testament_menu;
  persist_write_bool(BIBBLE_PERSIST_TESTAMENT_MENU, s_testament_menu);
  prv_set_book_range_for_book(s_selected_book);
  prv_update_status_layers();
  prv_grid_reload(BibbleGridKindBook);

  if (!s_testament_menu && window_stack_contains_window(s_testament_window)) {
    if (window_stack_contains_window(s_book_window)) {
      window_stack_remove(s_testament_window, false);
    } else {
      // Settings sits on the testament menu: swap the book list in beneath it.
      // Push before removing so the stack is never empty.
      window_stack_push(s_book_window, false);
      window_stack_remove(s_testament_window, false);
      window_stack_remove(s_settings_window, false);
      window_stack_push(s_settings_window, false);
      menu_layer_set_selected_index(s_settings_menu_layer, selected, MenuRowAlignCenter, false);
    }
  }
  if (s_settings_menu_layer) {
    menu_layer_reload_data(s_settings_menu_layer);
  }
}

static void prv_settings_select(MenuLayer *menu_layer, MenuIndex *cell_index, void *context) {
  (void)context;
  if (cell_index->row == 0) {
    s_dark_theme = !s_dark_theme;
    persist_write_bool(BIBBLE_PERSIST_DARK_THEME, s_dark_theme);
    prv_apply_theme();
  } else if (cell_index->row == 2) {
    s_smooth_scroll = !s_smooth_scroll;
    persist_write_bool(BIBBLE_PERSIST_SMOOTH_SCROLL, s_smooth_scroll);
    s_scroll_offset = 0;
    if (s_reader_body_layer) {
      layer_mark_dirty(s_reader_body_layer);
    }
    prv_autoscroll_schedule();
  } else if (cell_index->row == 3) {
    prv_toggle_testament_menu();
    return;
  } else {
    static const uint8_t sizes[] = { 14, 18, 24, 28 };
    char profile[8];
    uint8_t next = sizes[0];
    size_t i;

    for (i = 0; i < ARRAY_LENGTH(sizes); i += 1) {
      if (sizes[i] == s_font_size) {
        next = sizes[(i + 1) % ARRAY_LENGTH(sizes)];
        break;
      }
    }
    snprintf(profile, sizeof(profile), "%u%c", (unsigned int)next, s_bold_text ? 'b' : 'r');
    prv_apply_font_profile(profile);
    // The phone paginates for the font, so it must switch too; it is sent
    // ahead of the reload's page request, and the queue keeps that order.
    prv_send_message(BIBBLE_MSG_SET_SETTINGS, profile);
  }
  menu_layer_reload_data(menu_layer);
}

// The press that completed the chord is still delivered here; ignore up/down
// until a fresh press.
static void prv_settings_fresh_press(ClickRecognizerRef recognizer, void *context) {
  (void)recognizer;
  (void)context;
  s_chord_swallow = false;
}

static void prv_settings_move(ClickRecognizerRef recognizer, void *context) {
  (void)context;
  if (s_chord_swallow) {
    return;
  }
  menu_layer_set_selected_next(s_settings_menu_layer, click_recognizer_get_button_id(recognizer) == BUTTON_ID_UP,
                               MenuRowAlignCenter, true);
}

static void prv_settings_select_handler(ClickRecognizerRef recognizer, void *context) {
  MenuIndex index = menu_layer_get_selected_index(s_settings_menu_layer);

  (void)recognizer;
  (void)context;
  prv_settings_select(s_settings_menu_layer, &index, NULL);
}

static void prv_settings_click_config_provider(void *context) {
  (void)context;
  window_single_repeating_click_subscribe(BUTTON_ID_UP, 150, prv_settings_move);
  window_single_repeating_click_subscribe(BUTTON_ID_DOWN, 150, prv_settings_move);
  window_raw_click_subscribe(BUTTON_ID_UP, prv_settings_fresh_press, NULL, NULL);
  window_raw_click_subscribe(BUTTON_ID_DOWN, prv_settings_fresh_press, NULL, NULL);
  window_single_click_subscribe(BUTTON_ID_SELECT, prv_settings_select_handler);
}

static void prv_settings_window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(root);

  window_set_background_color(window, prv_bg());
  s_settings_status_bar = status_bar_layer_create();
  layer_add_child(root, status_bar_layer_get_layer(s_settings_status_bar));
  s_settings_menu_layer = menu_layer_create(
    GRect(0, STATUS_BAR_LAYER_HEIGHT, bounds.size.w, bounds.size.h - STATUS_BAR_LAYER_HEIGHT));
  menu_layer_set_callbacks(s_settings_menu_layer, NULL, (MenuLayerCallbacks){
    .get_num_rows = prv_settings_num_rows,
    .draw_row = prv_settings_draw_row,
    .select_click = prv_settings_select,
  });
  prv_theme_menu(s_settings_menu_layer, s_settings_status_bar);
  window_set_click_config_provider(window, prv_settings_click_config_provider);
  layer_add_child(root, menu_layer_get_layer(s_settings_menu_layer));
}

static void prv_settings_window_unload(Window *window) {
  (void)window;
  menu_layer_destroy(s_settings_menu_layer);
  s_settings_menu_layer = NULL;
  status_bar_layer_destroy(s_settings_status_bar);
  s_settings_status_bar = NULL;
  s_chord_swallow = false;
}

static void prv_show_settings_window(void) {
  if (window_stack_get_top_window() == s_settings_window && s_settings_window) {
    return;
  }
  if (!s_settings_window) {
    s_settings_window = window_create();
    window_set_window_handlers(s_settings_window, (WindowHandlers){
      .load = prv_settings_window_load,
      .unload = prv_settings_window_unload,
    });
  }
  window_stack_push(s_settings_window, true);
}

static void prv_init(void) {
  bool has_legacy_text_size = persist_exists(BIBBLE_PERSIST_LEGACY_LARGE_TEXT);
  bool legacy_large_text = has_legacy_text_size &&
                           persist_read_bool(BIBBLE_PERSIST_LEGACY_LARGE_TEXT);
  int32_t persisted_font_size = persist_exists(BIBBLE_PERSIST_FONT_SIZE)
    ? persist_read_int(BIBBLE_PERSIST_FONT_SIZE)
    : 0;

  s_font_size = prv_valid_font_size((uint8_t)persisted_font_size)
    ? (uint8_t)persisted_font_size
    : (has_legacy_text_size ? (legacy_large_text ? 18 : 14) : 18);
  s_bold_text = persist_exists(BIBBLE_PERSIST_FONT_BOLD)
    ? persist_read_bool(BIBBLE_PERSIST_FONT_BOLD)
    : (has_legacy_text_size ? legacy_large_text : true);
  s_dark_theme = persist_exists(BIBBLE_PERSIST_DARK_THEME) && persist_read_bool(BIBBLE_PERSIST_DARK_THEME);
  if (persist_exists(BIBBLE_PERSIST_TESTAMENT_MENU)) {
    s_testament_menu = persist_read_bool(BIBBLE_PERSIST_TESTAMENT_MENU);
  }
  s_smooth_scroll = persist_exists(BIBBLE_PERSIST_SMOOTH_SCROLL) &&
                    persist_read_bool(BIBBLE_PERSIST_SMOOTH_SCROLL);
  if (persist_exists(BIBBLE_PERSIST_MS_PER_CHAR)) {
    int32_t pace = persist_read_int(BIBBLE_PERSIST_MS_PER_CHAR);
    if (pace >= BIBBLE_MIN_MS_PER_CHAR && pace <= BIBBLE_MAX_MS_PER_CHAR) {
      s_ms_per_char = (uint16_t)pace;
    }
  }
  app_message_register_inbox_received(prv_inbox_received);
  app_message_register_inbox_dropped(prv_inbox_dropped);
  app_message_register_outbox_sent(prv_outbox_sent);
  app_message_register_outbox_failed(prv_outbox_failed);
  app_message_open(2240, 256);
  tick_timer_service_subscribe(MINUTE_UNIT, prv_minute_tick_handler);

#if defined(PBL_MICROPHONE)
  s_dictation_session = dictation_session_create(BIBBLE_DICTATION_LENGTH, prv_dictation_callback, NULL);
  if (s_dictation_session) {
    dictation_session_enable_confirmation(s_dictation_session, false);
  }
#endif

  s_book_window = window_create();
  window_set_window_handlers(s_book_window, (WindowHandlers){
    .load = prv_book_window_load,
    .appear = prv_book_window_appear,
    .unload = prv_book_window_unload,
  });
  s_testament_window = window_create();
  window_set_window_handlers(s_testament_window, (WindowHandlers){
    .load = prv_testament_window_load,
    .unload = prv_testament_window_unload,
  });
  prv_set_book_range_for_book(s_selected_book);
  window_stack_push(s_testament_menu ? s_testament_window : s_book_window, true);
  // Touch is handled for whichever window is on top, for the app's lifetime.
  touch_service_subscribe(prv_touch_handler, NULL);
  s_touch_subscribed = true;

  s_ready_timer = app_timer_register(BIBBLE_READY_DELAY_MS, prv_ready_timer_callback, NULL);
}

static void prv_deinit(void) {
  tick_timer_service_unsubscribe();
  if (s_touch_subscribed) {
    touch_service_unsubscribe();
    s_touch_subscribed = false;
  }
  if (s_ready_timer) {
    app_timer_cancel(s_ready_timer);
    s_ready_timer = NULL;
  }
  if (s_page_request_timer) {
    app_timer_cancel(s_page_request_timer);
    s_page_request_timer = NULL;
  }
  if (s_select_hold_timer) {
    app_timer_cancel(s_select_hold_timer);
    s_select_hold_timer = NULL;
  }
  if (s_outbox_retry_timer) {
    app_timer_cancel(s_outbox_retry_timer);
    s_outbox_retry_timer = NULL;
  }
  prv_cancel_page_response_timer();
  prv_autoscroll_stop(false);
  if (s_settings_window) {
    window_destroy(s_settings_window);
    s_settings_window = NULL;
  }
  if (s_search_window) {
    window_destroy(s_search_window);
    s_search_window = NULL;
  }
  if (s_reader_window) {
    window_destroy(s_reader_window);
    s_reader_window = NULL;
  }
  if (s_verse_window) {
    window_destroy(s_verse_window);
    s_verse_window = NULL;
  }
  if (s_chapter_window) {
    window_destroy(s_chapter_window);
    s_chapter_window = NULL;
  }
#if defined(PBL_MICROPHONE)
  if (s_dictation_session) {
    dictation_session_destroy(s_dictation_session);
    s_dictation_session = NULL;
  }
#endif
  if (s_book_window) {
    window_destroy(s_book_window);
    s_book_window = NULL;
  }
  if (s_testament_window) {
    window_destroy(s_testament_window);
    s_testament_window = NULL;
  }
}

int main(void) {
  prv_init();
  app_event_loop();
  prv_deinit();
}
