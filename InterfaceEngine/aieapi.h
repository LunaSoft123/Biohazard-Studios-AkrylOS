#ifndef AIEAPI_H
#define AIEAPI_H

#include <stdint.h>

#define AIELIB_MAGIC      0x4C454941 // 'AIEL'
#define AIELIB_TABLE_ADDR 0x00000A00

#define AIE_MAX_WINDOWS      16
#define AIE_MAX_CONTROLS     32
#define AIE_MAX_MENU_ITEMS   16
#define AIE_MAX_MENUBAR_ITEMS 6

#define AIE_MAX_LIST_ITEMS   48

typedef enum {
    AIE_CTRL_NONE = 0,
    AIE_CTRL_LABEL,
    AIE_CTRL_BUTTON,
    AIE_CTRL_EDIT,
    AIE_CTRL_CANVAS,
    AIE_CTRL_PROGRESSBAR,
    AIE_CTRL_LISTVIEW,
    AIE_CTRL_CHECKBOX,
    AIE_CTRL_RADIO,
    AIE_CTRL_SLIDER,
    AIE_CTRL_IMAGE,
    AIE_CTRL_TEXTBOX,
    AIE_CTRL_PANEL,
    AIE_CTRL_TABS
} AieControlType;


typedef enum {
    AIE_ICON_NONE = 0,
    AIE_ICON_FOLDER,
    AIE_ICON_PROG,
    AIE_ICON_LIB,
    AIE_ICON_TEXT,
    AIE_ICON_IMAGE,
    AIE_ICON_FILE
} AieIconType;

#define AIE_WIN_CLOSE    (1 << 0)
#define AIE_WIN_MAXIMIZE (1 << 1)
#define AIE_WIN_RESTORE  (1 << 2)
#define AIE_WIN_MINIMIZE (1 << 3)
#define AIE_WIN_TASKBAR  (1 << 4)
#define AIE_WIN_DEFAULT  (AIE_WIN_CLOSE | AIE_WIN_MAXIMIZE | AIE_WIN_RESTORE | AIE_WIN_MINIMIZE)

// Control anchors for automatic scaling when the window size changes
#define AIE_ANCHOR_LEFT   (1 << 0)
#define AIE_ANCHOR_TOP    (1 << 1)
#define AIE_ANCHOR_RIGHT  (1 << 2)
#define AIE_ANCHOR_BOTTOM (1 << 3)
#define AIE_ANCHOR_DEFAULT (AIE_ANCHOR_LEFT | AIE_ANCHOR_TOP)

// Desktop wallpaper display modes
#define AIE_WP_NONE    0
#define AIE_WP_CENTER  1
#define AIE_WP_TILE    2
#define AIE_WP_STRETCH 3

// Special coordinate for automatic window centering on any screen
#define AIE_POS_CENTER (-1)

typedef struct {
    int            id;
    int            active;
    int            type;
    int            state;
    int            x, y, w, h;
    char           text[64];
    uint8_t*       canvas_buf;
    int            val;
    int            count;
    int            scroll;
    const uint8_t* list_icons[AIE_MAX_LIST_ITEMS];
    char           list_items[AIE_MAX_LIST_ITEMS][32];
    uint8_t        anchor;
    uint8_t         disabled;
} AieControl;


typedef struct {
    int  active;
    int  x, y, w, h;
    int  count;
    int  hover_idx;
    int  owner_win_id;
    int  clicked_item_id;
    char items[AIE_MAX_MENU_ITEMS][32];
    int  item_ids[AIE_MAX_MENU_ITEMS];
} AiePopupMenu;

typedef struct {
    int  active;
    int  count;
    int  active_idx;
    int  clicked_idx;
    int  clicked_x;
    int  clicked_y;
    char titles[AIE_MAX_MENUBAR_ITEMS][16];
} AieMenuBar;

typedef struct {
    int        id;
    int        active;
    int        visible;
    int        noframe;
    int        clicked_ctrl_id;
    int        x, y, w, h;
    char       title[64];
    uint8_t    bg_color;
    AieControl controls[AIE_MAX_CONTROLS];
    char       key_buf[32];
    uint8_t    key_head;
    uint8_t    key_tail;
    AieMenuBar menubar;
    uint32_t   btn_flags;
    int        pressed_cap_btn;
    int        minimized;
    int        maximized;
    int        saved_x, saved_y, saved_w, saved_h;
    int        dblclicked_ctrl_id;
    int        rclick_pending;
    int        rclick_x, rclick_y;
} AieWindow;

typedef struct {
    uint32_t       magic;
    int            dirty;
    int            dirty_x, dirty_y, dirty_w, dirty_h;
    int            active_win_id;
    char           launch_path[64];
    AieWindow      windows[AIE_MAX_WINDOWS];
    AiePopupMenu   menu;
    uint8_t        server_running;
    const uint8_t* wallpaper;
    int            wp_w, wp_h;
    uint8_t        wp_mode;
} AieDesktopState;

typedef struct {
    uint32_t magic;
    void*    (*get_desktop)(void);
    int      (*create_window)(const char* title, int x, int y, int w, int h);
    void     (*show_window)(int win_id);
    void     (*close_window)(int win_id);
    int      (*add_label)(int win_id, int x, int y, const char* text);
    int      (*add_button)(int win_id, int x, int y, int w, int h, const char* text);
    int      (*add_edit)(int win_id, int x, int y, int w, int h, const char* text);
    void     (*set_control_text)(int win_id, int ctrl_id, const char* text);
    int      (*get_clicked_control)(int win_id);
    int      (*is_window_open)(int win_id);
    int      (*run_app)(const char* path);
    int      (*add_canvas)(int win_id, int x, int y, int w, int h);
    void     (*canvas_fill_rect)(int win_id, int ctrl_id, int x, int y, int w, int h, uint8_t color);
    void     (*invalidate_window)(int win_id);
    char     (*get_char)(int win_id);
    void     (*set_window_noframe)(int win_id, int noframe);
    void     (*menu_begin)(int win_id, int x, int y);
    void     (*menu_add_item)(int item_id, const char* text);
    void     (*menu_show)(void);
    int      (*get_clicked_menu_item)(int win_id);
    int      (*add_menubar_item)(int win_id, const char* title);
    int      (*get_clicked_menubar_item)(int win_id);
    void     (*get_menubar_anchor)(int win_id, int* out_x, int* out_y);
    int      (*add_progressbar)(int win_id, int x, int y, int w, int h, int percent);
    void     (*set_progressbar_value)(int win_id, int ctrl_id, int percent);
    int      (*add_listview)(int win_id, int x, int y, int w, int h);
    void     (*set_listview_data)(int win_id, int ctrl_id, const char** items, int count, int selected_idx, int scroll);
    int      (*add_checkbox)(int win_id, int x, int y, const char* text, int checked);
    int      (*add_radio)(int win_id, int x, int y, int group_id, const char* text, int checked);
    int      (*get_control_checked)(int win_id, int ctrl_id);
    void     (*set_control_checked)(int win_id, int ctrl_id, int checked);
    void     (*set_window_buttons)(int win_id, uint32_t btn_flags);
    void     (*minimize_window)(int win_id);
    void     (*maximize_window)(int win_id);
    void     (*restore_window)(int win_id);
    int      (*add_slider)(int win_id, int x, int y, int w, int h, int max_val, int cur_val);
    int      (*get_slider_value)(int win_id, int ctrl_id);
    void     (*set_slider_value)(int win_id, int ctrl_id, int val);
    int      (*create_taskbar)(int height);
    int      (*get_dblclicked_control)(int win_id);
    void     (*set_listview_icons)(int win_id, int ctrl_id, const uint8_t** icons, int count);
    int      (*add_image)(int win_id, int x, int y, int w, int h, const uint8_t* pixels, int img_w, int img_h);
    void     (*set_image)(int win_id, int ctrl_id, const uint8_t* pixels, int img_w, int img_h);
    void     (*get_control_size)(int win_id, int ctrl_id, int* out_w, int* out_h);
    void     (*set_control_anchor)(int win_id, int ctrl_id, uint8_t anchor);
    int      (*get_right_click)(int win_id, int* out_x, int* out_y);
    void     (*set_wallpaper)(const uint8_t* pixels, int w, int h, uint8_t mode);
    void     (*get_screen_size)(int* out_w, int* out_h);
    int      (*add_textbox)(int win_id, int x, int y, int w, int h, char* buf, int buf_size, int readonly);
    void     (*set_textbox_readonly)(int win_id, int ctrl_id, int readonly);
    char*    (*get_textbox_buf)(int win_id, int ctrl_id);
    int      (*load_image)(int win_id, int ctrl_id, const char* path);
    int      (*add_panel)(int win_id, int x, int y, int w, int h, int sunken);
    int      (*add_tabs)(int win_id, int x, int y, int w, int h, const char** tabs, int count, int active_idx);
    int      (*get_tab_index)(int win_id, int ctrl_id);
    void     (*set_control_enabled)(int win_id, int ctrl_id, int enabled);
} AieLibTable;

#define AIELIB ((AieLibTable*)AIELIB_TABLE_ADDR)

#endif
