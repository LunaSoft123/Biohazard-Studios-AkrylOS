#include "Command.h"
#include "akrnlib.h"
#include "../InterfaceEngine/aieapi.h"
#include "../InterfaceEngine/guifnt.h"

#define CHECK_AKRNLIB() do { \
    if (!AKRNLIB || AKRNLIB->magic != AKRNLIB_MAGIC) { \
        cmd_term_print("Error: AKRNLIB.LBA not loaded.\n"); \
        return; \
    } \
} while (0)

static int  g_win  = -1;
static int  g_canv = -1;
static int  g_cols = TERM_COLS;
static int  g_rows = TERM_ROWS;
static char term_buf[TERM_MAX_ROWS][TERM_MAX_COLS];
static int  cur_col = 0;
static int  cur_row = 0;
static int  term_dirty = 0;
static char cwd[MAX_PATH] = "";

typedef void (*CmdFunc)(int argc, char** argv);

typedef struct {
    const char* name;
    const char* desc;
    CmdFunc     fn;
} ShellCommand;

static void term_draw_cell(int col, int row, char c, int invert);

static void term_sync_size(void) {
    if (g_win < 0 || g_canv < 0 || !AIELIB || !AIELIB->get_control_size) return;
    int cw = 0, ch = 0;
    AIELIB->get_control_size(g_win, g_canv, &cw, &ch);
    if (cw >= CHAR_W && ch >= CHAR_H) {
        int nc = cw / CHAR_W;
        int nr = ch / CHAR_H;
        if (nc > TERM_MAX_COLS) nc = TERM_MAX_COLS;
        if (nr > TERM_MAX_ROWS) nr = TERM_MAX_ROWS;
        if (nc != g_cols || nr != g_rows) {
            g_cols = nc;
            g_rows = nr;
            if (cur_col >= g_cols) cur_col = g_cols - 1;
            if (cur_row >= g_rows) {
                int shift = cur_row - (g_rows - 1);
                for (int r = 0; r < TERM_MAX_ROWS; r++) {
                    for (int c = 0; c < TERM_MAX_COLS; c++) {
                        term_buf[r][c] = (r + shift < TERM_MAX_ROWS) ? term_buf[r + shift][c] : ' ';
                    }
                }
                cur_row = g_rows - 1;
            }
            for (int r = 0; r < g_rows; r++) {
                for (int c = 0; c < g_cols; c++) {
                    term_draw_cell(c, r, term_buf[r][c], (r == cur_row && c == cur_col));
                }
            }
            term_dirty = 1;
        }
    }
}

static void term_draw_cell(int col, int row, char c, int invert) {
    if (g_win < 0 || g_canv < 0) return;
    if (col < 0 || col >= g_cols || row < 0 || row >= g_rows) return;

    uint8_t fg = invert ? 0x00 : 0x07;
    uint8_t bg = invert ? 0x07 : 0x00;

    int px = col * CHAR_W;
    int py = row * CHAR_H;
    AIELIB->canvas_fill_rect(g_win, g_canv, px, py, CHAR_W, CHAR_H, bg);

    uint8_t idx = (uint8_t)c;
    if (idx < 32 || idx > 127) idx = ' ';
    const uint8_t* glyph = gui_font_8x16[idx - 32];

    for (int r = 0; r < 16; r++) {
        uint8_t bits = glyph[r];
        if (!bits) continue;
        int bit_c = 0;
        while (bit_c < 8) {
            if (bits & (0x80 >> bit_c)) {
                int start = bit_c;
                while (bit_c < 8 && (bits & (0x80 >> bit_c))) bit_c++;
                AIELIB->canvas_fill_rect(g_win, g_canv, px + start, py + r, bit_c - start, 1, fg);
            } else {
                bit_c++;
            }
        }
    }
}

static void term_redraw_all(void) {
    term_sync_size();
    for (int r = 0; r < g_rows; r++) {
        for (int c = 0; c < g_cols; c++) {
            term_draw_cell(c, r, term_buf[r][c], (r == cur_row && c == cur_col));
        }
    }
    term_dirty = 1;
}

void cmd_init_terminal(int win_id, int canv_id) {
    g_win  = win_id;
    g_canv = canv_id;
    cmd_term_clear();
}

void cmd_term_clear(void) {
    term_sync_size();
    for (int r = 0; r < TERM_MAX_ROWS; r++) {
        for (int c = 0; c < TERM_MAX_COLS; c++) {
            term_buf[r][c] = ' ';
        }
    }
    cur_col = 0;
    cur_row = 0;
    term_redraw_all();
}

static void term_scroll(void) {
    term_sync_size();
    for (int r = 1; r < g_rows; r++) {
        for (int c = 0; c < TERM_MAX_COLS; c++) {
            term_buf[r - 1][c] = term_buf[r][c];
        }
    }
    for (int c = 0; c < TERM_MAX_COLS; c++) {
        term_buf[g_rows - 1][c] = ' ';
    }
    cur_row = g_rows - 1;
    term_redraw_all();
}

void cmd_term_putchar(char c) {
    term_sync_size();
    term_draw_cell(cur_col, cur_row, term_buf[cur_row][cur_col], 0);

    if (c == '\r') {
        cur_col = 0;
    } else if (c == '\n') {
        cur_col = 0;
        cur_row++;
        if (cur_row >= g_rows) term_scroll();
    } else if (c == '\b') {
        if (cur_col > 0) {
            cur_col--;
            term_buf[cur_row][cur_col] = ' ';
            term_draw_cell(cur_col, cur_row, ' ', 0);
        }
    } else {
        term_buf[cur_row][cur_col] = c;
        term_draw_cell(cur_col, cur_row, c, 0);
        cur_col++;
        if (cur_col >= g_cols) {
            cur_col = 0;
            cur_row++;
            if (cur_row >= g_rows) term_scroll();
        }
    }
    term_draw_cell(cur_col, cur_row, term_buf[cur_row][cur_col], 1);
    term_dirty = 1;
}
void cmd_term_print(const char* str) {
    if (!str) return;
    while (*str) cmd_term_putchar(*str++);
}

void cmd_term_flush(void) {
    if (term_dirty && g_win >= 0) {
        AIELIB->invalidate_window(g_win);
        term_dirty = 0;
    }
}

static void term_print_uint(uint32_t num) {
    char tmp[16];
    int t = 0;
    if (num == 0) { cmd_term_putchar('0'); return; }
    while (num > 0) { tmp[t++] = (char)('0' + (num % 10)); num /= 10; }
    while (t > 0) cmd_term_putchar(tmp[--t]);
}

static char upcase(char c) {
    return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c;
}

static void str_copy(char* dst, const char* src, int max) {
    int i = 0;
    while (src[i] && i < max - 1) { dst[i] = src[i]; i++; }
    dst[i] = '\0';
}

static int str_len(const char* s) {
    int n = 0;
    while (s && s[n]) n++;
    return n;
}

static void print_2d(uint8_t v) {
    if (v < 10) cmd_term_putchar('0');
    term_print_uint(v);
}

void cmd_get_prompt(char* out) {
    char drv = 'C';
    if (AKRNLIB && AKRNLIB->magic == AKRNLIB_MAGIC && AKRNLIB->get_drive) {
        char d = AKRNLIB->get_drive();
        if (d >= 'A' && d <= 'Z') drv = d;
        else if (d >= 'a' && d <= 'z') drv = (char)(d - 'a' + 'A');
    }
    out[0] = drv;
    out[1] = ':';
    out[2] = '\\';
    str_copy(out + 3, cwd, MAX_PATH - 3);
}

static void resolve_path(const char* arg, char* out) {
    if (!arg || !arg[0]) { cmd_get_prompt(out); return; }
    if (arg[1] == ':') {
        int i = 0;
        while (arg[i] && i < MAX_PATH - 1) { out[i] = upcase(arg[i]); i++; }
        out[i] = '\0';
        return;
    }
    cmd_get_prompt(out);
    int p = AKRNLIB->strlen(out);
    if (arg[0] == '\\' || arg[0] == '/') { p = 3; arg++; }
    else if (p > 3 && p < MAX_PATH - 2) out[p++] = '\\';

    while (*arg && p < MAX_PATH - 1) {
        out[p++] = (*arg == '/') ? '\\' : upcase(*arg);
        arg++;
    }
    out[p] = '\0';
}

static void cmd_help(int argc, char** argv);

static void cmd_ver(int argc, char** argv) {
    (void)argc; (void)argv;
    cmd_term_print("AkrylOS 0.6e Command Prompt\n");
}

static void cmd_mem(int argc, char** argv) {
    (void)argc; (void)argv;
    uint32_t total = AKRNLIB->mem_total_kb();
    uint32_t free  = AKRNLIB->mem_free_kb();
    uint32_t used  = (total >= free) ? (total - free) : 0;
    cmd_term_print("Total: "); term_print_uint(total / 1024); cmd_term_print(" MB\n");
    cmd_term_print("Used : "); term_print_uint(used / 1024);  cmd_term_print(" MB\n");
    cmd_term_print("Free : "); term_print_uint(free / 1024);  cmd_term_print(" MB\n");
}

static void cmd_memtest(int argc, char** argv) {
    if (argc < 2) { cmd_term_print("Usage: memtest <MB>\n"); return; }
    uint32_t mb = 0;
    for (int i = 0; argv[1][i] >= '0' && argv[1][i] <= '9'; i++) {
        mb = mb * 10 + (uint32_t)(argv[1][i] - '0');
    }
    if (mb == 0 || mb > 3500) { cmd_term_print("Specify 1..3500 MB.\n"); return; }
    uint32_t bytes = mb * 1024 * 1024;
    uint8_t* ptr = (uint8_t*)AKRNLIB->malloc(bytes);
    if (!ptr) { cmd_term_print("Out of memory!\n"); return; }
    ptr[0] = 0xAA; ptr[bytes / 2] = 0x55; ptr[bytes - 1] = 0xFF;
    if (ptr[0] == 0xAA && ptr[bytes / 2] == 0x55 && ptr[bytes - 1] == 0xFF) {
        cmd_term_print("Verified "); term_print_uint(mb); cmd_term_print(" MB OK.\n");
    }
    AKRNLIB->free(ptr);
}

static void cmd_cpu(int argc, char** argv) {
    (void)argc; (void)argv;
    char vendor[64];
    for (int i = 0; i < 64; i++) vendor[i] = 0;
    AKRNLIB->cpu_vendor(vendor);
    cmd_term_print("CPU: ");
    cmd_term_print(vendor[0] ? vendor : "x86");
    cmd_term_putchar('\n');
}

static void cmd_time(int argc, char** argv) {
    (void)argc; (void)argv;
    uint8_t h = 0, m = 0, s = 0, d = 0, mo = 0;
    uint16_t y = 0;
    AKRNLIB->get_time(&h, &m, &s);
    AKRNLIB->get_date(&d, &mo, &y);
    print_2d(d); cmd_term_putchar('.'); print_2d(mo); cmd_term_putchar('.'); term_print_uint(y);
    cmd_term_print(" ");
    print_2d(h); cmd_term_putchar(':'); print_2d(m); cmd_term_putchar(':'); print_2d(s);
    cmd_term_putchar('\n');
}

static void cmd_dir(int argc, char** argv) {
    CHECK_AKRNLIB();
    char path[MAX_PATH], name[16];
    resolve_path((argc > 1) ? argv[1] : "", path);
    cmd_term_print("Dir of "); cmd_term_print(path); cmd_term_print("\n");

    uint8_t attr = 0;
    uint32_t size = 0, count = 0;
    for (uint32_t i = 0; AKRNLIB->list_entry(path, i, name, &attr, &size); i++) {
        cmd_term_print(" ");
        cmd_term_print(name);
        int pad = 14 - AKRNLIB->strlen(name);
        while (pad-- > 0) cmd_term_putchar(' ');
        if (attr & 0x10) cmd_term_print("<DIR>\n");
        else { term_print_uint(size); cmd_term_print(" B\n"); }
        count++;
    }
    if (count == 0) cmd_term_print(" (empty)\n");
}

static void cmd_drives(int argc, char** argv) {
    (void)argc; (void)argv;
    uint32_t mask = AKRNLIB->get_drives_mask ? AKRNLIB->get_drives_mask() : 0;
    char cur = AKRNLIB->get_drive ? AKRNLIB->get_drive() : 'C';
    for (int i = 0; i < 26; i++) {
        if (mask & (1U << i)) {
            char letter = (char)('A' + i);
            cmd_term_print(letter == cur ? " * " : "   ");
            cmd_term_putchar(letter);
            cmd_term_print(":\n");
        }
    }
}

static void cmd_copy(int argc, char** argv) {
    if (argc < 3) { cmd_term_print("Usage: copy <src> <dst>\n"); return; }
    char src_path[128], dst_path[128];
    resolve_path(argv[1], src_path);
    resolve_path(argv[2], dst_path);

    uint32_t max_size = 64 * 1024;
    uint8_t* buf = (uint8_t*)AKRNLIB->malloc(max_size);
    if (!buf) { cmd_term_print("Out of memory.\n"); return; }

    uint32_t bytes_read = 0;
    if (!AKRNLIB->read_file(src_path, buf, max_size, &bytes_read)) {
        cmd_term_print("Read error.\n");
        AKRNLIB->free(buf);
        return;
    }
    if (AKRNLIB->write_file(dst_path, buf, bytes_read)) cmd_term_print("1 file(s) copied.\n");
    else cmd_term_print("Write error.\n");
    AKRNLIB->free(buf);
}

static void cmd_rmdir(int argc, char** argv) {
    if (argc < 2) { cmd_term_print("Usage: rmdir <dir>\n"); return; }
    char path[128];
    resolve_path(argv[1], path);
    if (AKRNLIB->rmdir && AKRNLIB->rmdir(path)) cmd_term_print("Removed.\n");
    else cmd_term_print("Error removing dir.\n");
}

static void cmd_del(int argc, char** argv) {
    if (argc < 2) { cmd_term_print("Usage: del <file>\n"); return; }
    char path[128];
    resolve_path(argv[1], path);
    if (AKRNLIB->delete_file && AKRNLIB->delete_file(path)) cmd_term_print("Deleted.\n");
    else cmd_term_print("Cannot delete.\n");
}

static void cmd_ren(int argc, char** argv) {
    if (argc < 3) { cmd_term_print("Usage: ren <old> <new>\n"); return; }
    char old_path[128];
    resolve_path(argv[1], old_path);
    const char* new_name = argv[2];
    for (int i = 0; argv[2][i] != '\0'; i++) {
        if (argv[2][i] == '\\' || argv[2][i] == '/') new_name = &argv[2][i + 1];
    }
    if (AKRNLIB->rename_file && AKRNLIB->rename_file(old_path, new_name)) cmd_term_print("Renamed.\n");
    else cmd_term_print("Cannot rename.\n");
}

static void cmd_cd(int argc, char** argv) {
    if (argc < 2) return;
    if (AKRNLIB->str_eq_icase(argv[1], "\\") || AKRNLIB->str_eq_icase(argv[1], "/")) {
        cwd[0] = '\0';
        return;
    }
    if (AKRNLIB->str_eq_icase(argv[1], "..")) {
        int last = -1;
        for (int i = 0; cwd[i]; i++) if (cwd[i] == '\\') last = i;
        if (last >= 0) cwd[last] = '\0';
        else cwd[0] = '\0';
        return;
    }
    char target[MAX_PATH], dummy_name[16];
    uint8_t dummy_attr;
    uint32_t dummy_size;
    resolve_path(argv[1], target);
    if (AKRNLIB->list_entry(target, 0, dummy_name, &dummy_attr, &dummy_size) || target[3] == '\0') {
        str_copy(cwd, target + 3, MAX_PATH);
    } else {
        cmd_term_print("Dir not found.\n");
    }
}

static void cmd_mkdir(int argc, char** argv) {
    if (argc < 2) { cmd_term_print("Usage: mkdir <dir>\n"); return; }
    char path[MAX_PATH];
    resolve_path(argv[1], path);
    if (!AKRNLIB->mkdir(path)) cmd_term_print("Failed.\n");
}

static void cmd_cat(int argc, char** argv) {
    if (argc < 2) { cmd_term_print("Usage: cat <file>\n"); return; }
    CHECK_AKRNLIB();
    char path[MAX_PATH];
    resolve_path(argv[1], path);
    uint8_t* buf = (uint8_t*)AKRNLIB->malloc(65536);
    if (!buf) return;
    uint32_t sz = 0;
    if (AKRNLIB->read_file(path, buf, 65535, &sz)) {
        buf[sz] = '\0';
        cmd_term_print((char*)buf);
        cmd_term_putchar('\n');
    } else {
        cmd_term_print("File not found.\n");
    }
    AKRNLIB->free(buf);
}

static void cmd_write(int argc, char** argv) {
    if (argc < 3) { cmd_term_print("Usage: write <file> \"<text>\"\n"); return; }
    CHECK_AKRNLIB();
    char path[MAX_PATH];
    resolve_path(argv[1], path);
    uint32_t len = (uint32_t)AKRNLIB->strlen(argv[2]);
    if (AKRNLIB->write_file(path, (const uint8_t*)argv[2], len)) cmd_term_print("Saved.\n");
    else cmd_term_print("Write error.\n");
}

static void cmd_cls(int argc, char** argv) {
    (void)argc; (void)argv;
    cmd_term_clear();
}

static void cmd_reboot(int argc, char** argv) {
    (void)argc; (void)argv;
    AKRNLIB->reboot();
}

static void cmd_shutdown(int argc, char** argv) {
    (void)argc; (void)argv;
    AKRNLIB->shutdown();
}

static const ShellCommand cmds[] = {
    { "help",     "Show commands",        cmd_help     },
    { "ver",      "OS version",           cmd_ver      },
    { "mem",      "RAM usage",            cmd_mem      },
    { "memtest",  "Test N MB RAM",        cmd_memtest  },
    { "cpu",      "CPU info",             cmd_cpu      },
    { "time",     "Date and time",        cmd_time     },
    { "dir",      "List directory",       cmd_dir      },
    { "cd",       "Change directory",     cmd_cd       },
    { "mkdir",    "Create directory",     cmd_mkdir    },
    { "rmdir",    "Remove directory",     cmd_rmdir    },
    { "cat",      "Read file",            cmd_cat      },
    { "write",    "Write file",           cmd_write    },
    { "cls",      "Clear screen",         cmd_cls      },
    { "reboot",   "Reboot PC",            cmd_reboot   },
    { "shutdown", "Power off PC",         cmd_shutdown },
    { "drives",   "Mounted drives",       cmd_drives   },
    { "copy",     "Copy file",            cmd_copy     },
    { "del",      "Delete file",          cmd_del      },
    { "ren",      "Rename file",          cmd_ren      },
    { 0, 0, 0 }
};

static void cmd_help(int argc, char** argv) {
    (void)argc; (void)argv;
    for (int i = 0; cmds[i].name; i++) {
        cmd_term_print(" ");
        cmd_term_print(cmds[i].name);
        int pad = 10 - AKRNLIB->strlen(cmds[i].name);
        while (pad-- > 0) cmd_term_putchar(' ');
        cmd_term_print("- ");
        cmd_term_print(cmds[i].desc);
        cmd_term_putchar('\n');
    }
}

static int parse_args(char* line, char** argv) {
    int argc = 0;
    while (*line && argc < MAX_ARGS) {
        while (*line == ' ') line++;
        if (!*line) break;
        if (*line == '"') {
            line++;
            argv[argc++] = line;
            while (*line && *line != '"') line++;
        } else {
            argv[argc++] = line;
            while (*line && *line != ' ') line++;
        }
        if (*line) *line++ = '\0';
    }
    return argc;
}

static void run_prg(const char* name) {
    char path[MAX_PATH];
    const char* dirs[3] = { 0, "C:\\AKRYLOS", "C:\\PROGRAMS" };

    for (int s = 0; s < 3; s++) {
        if (s == 0) {
            resolve_path(name, path);
        } else {
            str_copy(path, dirs[s], MAX_PATH);
            int p = AKRNLIB->strlen(path);
            path[p++] = '\\';
            int i = 0;
            while (name[i] && p < MAX_PATH - 5) path[p++] = upcase(name[i++]);
            path[p] = '\0';
        }

        int has_ext = 0;
        for (int i = 0; path[i]; i++) if (path[i] == '.') has_ext = 1;
        if (!has_ext) {
            int p = AKRNLIB->strlen(path);
            path[p++] = '.'; path[p++] = 'P'; path[p++] = 'R'; path[p++] = 'G';
            path[p] = '\0';
        }

        uint8_t dummy_buf[4];
        uint32_t dummy_sz = 0;
        if (AKRNLIB->read_file(path, dummy_buf, 4, &dummy_sz)) {
            if (AIELIB->run_app) {
                AIELIB->run_app(path);
                cmd_term_print("Started ");
                cmd_term_print(path);
                cmd_term_putchar('\n');
                return;
            }
        }
    }
    cmd_term_print("Unknown command.\n");
}

void cmd_execute_line(char* line, int* should_exit) {
    char* argv[MAX_ARGS];
    int argc = parse_args(line, argv);
    if (argc == 0) return;

    if (AKRNLIB->str_eq_icase(argv[0], "exit")) {
        if (should_exit) *should_exit = 1;
        return;
    }

    if (AKRNLIB->strlen(argv[0]) == 2 && argv[0][1] == ':') {
        char drv = upcase(argv[0][0]);
        if (AKRNLIB->set_drive && AKRNLIB->set_drive(drv)) cwd[0] = '\0';
        else cmd_term_print("Invalid drive.\n");
        return;
    }

    for (int i = 0; cmds[i].name; i++) {
        if (AKRNLIB->str_eq_icase(argv[0], cmds[i].name)) {
            cmds[i].fn(argc, argv);
            return;
        }
    }

    int len = AKRNLIB->strlen(argv[0]);
    if (len >= 4 && AKRNLIB->str_eq_icase(&argv[0][len - 4], ".krn")) {
        cmd_term_print("Access denied: kernel image cannot be executed.\n");
        return;
    }

    run_prg(argv[0]);
}

int prog_main(void) {
    while (AIELIB->magic != AIELIB_MAGIC || !AIELIB->create_window || !AIELIB->add_canvas) {
        __asm__ __volatile__("pause");
    }

    int win = AIELIB->create_window("Command Prompt", 140, 80, CANV_W + 16, CANV_H + 38);
    if (win < 0) return 1;

    if (AIELIB->set_window_buttons) {
        AIELIB->set_window_buttons(win, AIE_WIN_CLOSE | AIE_WIN_MAXIMIZE | AIE_WIN_RESTORE | AIE_WIN_MINIMIZE);
    }

    int canv = AIELIB->add_canvas(win, 4, 4, CANV_W, CANV_H);
    if (canv < 0) return 1;

    cmd_init_terminal(win, canv);
    cmd_term_print("AkrylOS Command Prompt.\nType 'help', 'calc' or 'matrix'.\n\n");
    AIELIB->show_window(win);
    cmd_term_flush();

    char line[MAX_LINE];
    char prompt[MAX_PATH];

    while (AIELIB->is_window_open(win)) {
        cmd_get_prompt(prompt);
        cmd_term_print(prompt);
        cmd_term_print(">");
        cmd_term_flush();

        int len = 0;
        line[0] = '\0';

        while (AIELIB->is_window_open(win)) {
            char c = AIELIB->get_char ? AIELIB->get_char(win) : 0;
            if (!c) {
                __asm__ __volatile__("pause");
                continue;
            }

            if (c == '\r' || c == '\n') {
                cmd_term_putchar('\n');
                cmd_term_flush();
                line[len] = '\0';
                break;
            } else if (c == '\b') {
                if (len > 0) {
                    len--;
                    line[len] = '\0';
                    cmd_term_putchar('\b');
                    cmd_term_flush();
                }
            } else if (c >= 32 && c < 127 && len < MAX_LINE - 1) {
                line[len++] = c;
                line[len] = '\0';
                cmd_term_putchar(c);
                cmd_term_flush();
            }
        }

        if (!AIELIB->is_window_open(win)) break;

        int should_exit = 0;
        cmd_execute_line(line, &should_exit);
        cmd_term_flush();

        if (should_exit) {
            AIELIB->close_window(win);
            break;
        }
    }

    return 0;
}
