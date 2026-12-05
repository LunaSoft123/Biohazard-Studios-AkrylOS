#include <stdint.h>

// =========================================================================
// 1. СИСТЕМНЫЕ ВЫЗОВЫ AKRYLOS (INT 0x80)
// =========================================================================
static inline void sys_print(const char* str) {
    uint32_t ret;
    __asm__ __volatile__("int $0x80" : "=a"(ret) : "a"(1), "b"(str) : "memory");
}

static inline void sys_putchar(char c) {
    uint32_t ret;
    __asm__ __volatile__("int $0x80" : "=a"(ret) : "a"(2), "b"((uint32_t)c) : "memory");
}

static inline char sys_getchar(void) {
    uint32_t ret;
    __asm__ __volatile__("int $0x80" : "=a"(ret) : "a"(3) : "memory");
    return (char)ret;
}

static inline void sys_clear(void) {
    uint32_t ret;
    __asm__ __volatile__("int $0x80" : "=a"(ret) : "a"(4) : "memory");
}

static inline void sys_reboot(void) {
    uint32_t ret;
    __asm__ __volatile__("int $0x80" : "=a"(ret) : "a"(5) : "memory");
}

static inline void sys_shutdown(void) {
    uint32_t ret;
    __asm__ __volatile__("int $0x80" : "=a"(ret) : "a"(6) : "memory");
}

static inline int sys_exec(const char* path, uint32_t load_addr) {
    uint32_t ret;
    __asm__ __volatile__("int $0x80" : "=a"(ret) : "a"(7), "b"(path), "c"(load_addr) : "memory");
    return (int)ret;
}

static inline char sys_getdrive(void) {
    uint32_t ret;
    __asm__ __volatile__("int $0x80" : "=a"(ret) : "a"(9) : "memory");
    return (char)ret;
}

static inline int sys_chdrive(char letter) {
    uint32_t ret;
    __asm__ __volatile__("int $0x80" : "=a"(ret) : "a"(10), "b"((uint32_t)letter) : "memory");
    return (int)ret;
}

static inline uint32_t sys_getdrives(void) {
    uint32_t ret;
    __asm__ __volatile__("int $0x80" : "=a"(ret) : "a"(11) : "memory");
    return ret;
}

static inline int sys_list_entry(const char* dir_path, uint32_t index, char* name13, uint8_t* attr, uint32_t* size) {
    uint32_t args[5] = { (uint32_t)dir_path, index, (uint32_t)name13, (uint32_t)attr, (uint32_t)size };
    uint32_t ret;
    __asm__ __volatile__("int $0x80" : "=a"(ret) : "a"(12), "b"(args) : "memory");
    return (int)ret;
}

// =========================================================================
// 2. БАЗОВЫЕ СТРОКОВЫЕ УТИЛИТЫ
// =========================================================================
static char to_upper(char c) {
    return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c;
}

static int str_len(const char* s) {
    int n = 0;
    while (s[n]) n++;
    return n;
}

static int str_eq_icase(const char* a, const char* b) {
    while (*a && *b) {
        if (to_upper(*a) != to_upper(*b)) return 0;
        a++; b++;
    }
    return (*a == '\0' && *b == '\0');
}

static int str_starts_icase(const char* s, const char* prefix) {
    while (*prefix) {
        if (to_upper(*s) != to_upper(*prefix)) return 0;
        s++; prefix++;
    }
    return 1;
}

static void print_uint(uint32_t num) {
    char buf[12];
    int i = 0;
    if (num == 0) { sys_putchar('0'); return; }
    while (num > 0) {
        buf[i++] = (char)('0' + (num % 10));
        num /= 10;
    }
    while (i > 0) sys_putchar(buf[--i]);
}

// =========================================================================
// 3. РАБОТА С ПУТЯМИ И КАТАЛОГАМИ
// =========================================================================
static void make_dir_path(char drive, const char* cwd, char* out) {
    out[0] = drive;
    out[1] = ':';
    out[2] = '\\';
    int p = 3;
    for (int i = 0; cwd[i] && p < 62; i++) {
        out[p++] = cwd[i];
    }
    out[p] = '\0';
}

static void cmd_cd(const char* arg, char* cwd) {
    while (*arg == ' ') arg++;
    if (*arg == '\0') {
        char path[64];
        make_dir_path(sys_getdrive(), cwd, path);
        sys_print(path);
        sys_putchar('\n');
        return;
    }

    char next_cwd[60];
    int i = 0;
    while (cwd[i]) { next_cwd[i] = cwd[i]; i++; }
    next_cwd[i] = '\0';

    if (arg[0] == '\\' || arg[0] == '/') {
        next_cwd[0] = '\0';
        arg++;
    }

    while (*arg) {
        while (*arg == '\\' || *arg == '/' || *arg == ' ') arg++;
        if (*arg == '\0') break;

        if (arg[0] == '.' && (arg[1] == '\0' || arg[1] == '\\' || arg[1] == '/')) {
            arg++;
            continue;
        }

        if (arg[0] == '.' && arg[1] == '.' && (arg[2] == '\0' || arg[2] == '\\' || arg[2] == '/')) {
            int len = str_len(next_cwd);
            while (len > 0 && next_cwd[len - 1] != '\\') len--;
            if (len > 0 && next_cwd[len - 1] == '\\') len--;
            next_cwd[len] = '\0';
            arg += 2;
            continue;
        }

        int len = str_len(next_cwd);
        if (len > 0 && len < 55) next_cwd[len++] = '\\';
        while (*arg && *arg != '\\' && *arg != '/' && *arg != ' ' && len < 58) {
            next_cwd[len++] = to_upper(*arg++);
        }
        while (*arg && *arg != '\\' && *arg != '/') arg++;
        next_cwd[len] = '\0';
    }

    char full_path[64];
    make_dir_path(sys_getdrive(), next_cwd, full_path);

    char dummy_name[16];
    uint8_t dummy_attr = 0;
    uint32_t dummy_size = 0;

    if (sys_list_entry(full_path, 0xFFFFFFFF, dummy_name, &dummy_attr, &dummy_size)) {
        int j = 0;
        while (next_cwd[j]) { cwd[j] = next_cwd[j]; j++; }
        cwd[j] = '\0';
    } else {
        sys_print("Invalid directory.\n");
    }
}

static void cmd_dir(const char* cwd) {
    char full_path[64];
    make_dir_path(sys_getdrive(), cwd, full_path);

    sys_print(" Directory of ");
    sys_print(full_path);
    sys_print("\n\n");

    char name[16];
    uint8_t attr = 0;
    uint32_t size = 0;
    uint32_t count = 0;

    for (uint32_t i = 0; sys_list_entry(full_path, i, name, &attr, &size); i++) {
        sys_print("  ");
        sys_print(name);
        int pad = 15 - str_len(name);
        while (pad-- > 0) sys_putchar(' ');

        if (attr & 0x10) {
            sys_print("<DIR>\n");
        } else {
            print_uint(size);
            sys_print(" bytes\n");
        }
        count++;
    }

    if (count == 0) sys_print("  (empty)\n");
    sys_putchar('\n');
}

// =========================================================================
// 4. ЗАПУСК ВНЕШНИХ ПРОГРАММ (.PRG)
// =========================================================================
static int is_protected_system_name(const char* cmd) {
    return str_eq_icase(cmd, "SHELL")      || str_eq_icase(cmd, "SHELL.PRG") ||
           str_eq_icase(cmd, "SESMGR")     || str_eq_icase(cmd, "SESMGR.KRN") ||
           str_eq_icase(cmd, "AKRYLOS")    || str_eq_icase(cmd, "AKRYLOS.KRN") ||
           str_eq_icase(cmd, "HAL")        || str_eq_icase(cmd, "HAL.LBA");
}

static void format_exec_path(const char* name, char drive, const char* dir, char* out) {
    int p = 0;
    out[p++] = drive;
    out[p++] = ':';
    out[p++] = '\\';

    if (dir && dir[0] != '\0') {
        for (int i = 0; dir[i] && p < 48; i++) out[p++] = dir[i];
        out[p++] = '\\';
    }

    int has_dot = 0;
    for (int i = 0; name[i] && p < 58; i++) {
        if (name[i] == '.') has_dot = 1;
        out[p++] = to_upper(name[i]);
    }

    if (!has_dot) {
        out[p++] = '.';
        out[p++] = 'P';
        out[p++] = 'R';
        out[p++] = 'G';
    }
    out[p] = '\0';
}

static void run_external(const char* cmd, const char* cwd) {
    if (is_protected_system_name(cmd)) {
        sys_print("System module is already running.\n");
        return;
    }

    char path[64];

    // 1. Если указан явный путь со слэшем или двоеточием (например C:\AKRYLOS\CALC.PRG)
    int has_sep = 0;
    for (int i = 0; cmd[i]; i++) {
        if (cmd[i] == ':' || cmd[i] == '\\' || cmd[i] == '/') { has_sep = 1; break; }
    }

    if (has_sep) {
        int p = 0;
        while (cmd[p] && p < 63) { path[p] = to_upper(cmd[p]); p++; }
        path[p] = '\0';
        if (sys_exec(path, 0x00070000)) return;
        sys_print("Bad command or file name.\n");
        return;
    }

    // 2. Ищем в текущей директории
    format_exec_path(cmd, sys_getdrive(), cwd, path);
    if (sys_exec(path, 0x00070000)) return;

    // 3. Ищем в системном каталоге C:\AKRYLOS\
    format_exec_path(cmd, 'C', "AKRYLOS", path);
    if (sys_exec(path, 0x00070000)) return;

    sys_print("Bad command or file name.\n");
}

// =========================================================================
// 5. ГЛАВНЫЙ ЦИКЛ ОБОЛОЧКИ
// =========================================================================
void shell_main(void) {
    char raw_cmd[64];
    char cwd[60];
    char prompt[64];
    cwd[0] = '\0';

    sys_print("AkrylOS v0.1 native shell\n");
    sys_print("Type 'help' for built-in commands.\n\n");

    while (1) {
        make_dir_path(sys_getdrive(), cwd, prompt);
        sys_print(prompt);
        sys_print(">");

        int len = 0;
        while (1) {
            char c = sys_getchar();
            if (c == '\n') {
                sys_putchar('\n');
                raw_cmd[len] = '\0';
                break;
            } else if (c == '\b') {
                if (len > 0) {
                    len--;
                    sys_putchar('\b');
                }
            } else if (len < 62) {
                raw_cmd[len++] = c;
                sys_putchar(c);
            }
        }

        // Обрезаем пробелы в начале и конце
        while (len > 0 && raw_cmd[len - 1] == ' ') raw_cmd[--len] = '\0';
        char* cmd = raw_cmd;
        while (*cmd == ' ') cmd++;
        if (*cmd == '\0') continue;

        // 1. Смена диска (например, C:, D:)
        if (str_len(cmd) == 2 && cmd[1] == ':') {
            if (sys_chdrive(cmd[0])) {
                cwd[0] = '\0';
            } else {
                sys_print("Invalid drive specification.\n");
            }
            continue;
        }

        // 2. Встроенные команды
        if (str_eq_icase(cmd, "help")) {
            sys_print("Built-in commands:\n");
            sys_print("  help     - Display this help message\n");
            sys_print("  ver      - Display AkrylOS version\n");
            sys_print("  drives   - List detected logical drives\n");
            sys_print("  dir      - List files and directories\n");
            sys_print("  cd <dir> - Change current directory\n");
            sys_print("  cls      - Clear the screen\n");
            sys_print("  <drive>: - Switch active drive (e.g. C:, D:)\n");
            sys_print("  reboot   - Restart the computer\n");
            sys_print("  shutdown - Shut down the computer\n");
        }
        else if (str_eq_icase(cmd, "ver")) {
            sys_print("AkrylOS v0.1 native shell\n");
        }
        else if (str_eq_icase(cmd, "drives")) {
            uint32_t mask = sys_getdrives();
            sys_print("Detected drives: ");
            for (int i = 0; i < 26; i++) {
                if (mask & (1U << i)) {
                    sys_putchar((char)('A' + i));
                    sys_print(": ");
                }
            }
            sys_putchar('\n');
        }
        else if (str_eq_icase(cmd, "dir")) {
            cmd_dir(cwd);
        }
        else if (str_eq_icase(cmd, "cd")) {
            cmd_cd("", cwd);
        }
        else if (str_starts_icase(cmd, "cd ")) {
            cmd_cd(cmd + 3, cwd);
        }
        else if (str_eq_icase(cmd, "cd..")) {
            cmd_cd("..", cwd);
        }
        else if (str_eq_icase(cmd, "cd/")) {
            cmd_cd("/", cwd);
        }
        else if (str_eq_icase(cmd, "cls")) {
            sys_clear();
        }
        else if (str_eq_icase(cmd, "reboot")) {
            sys_reboot();
        }
        else if (str_eq_icase(cmd, "shutdown")) {
            sys_shutdown();
        }
        else {
            run_external(cmd, cwd);
        }
    }
}
