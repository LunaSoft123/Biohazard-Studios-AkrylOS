#include <stdint.h>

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

static void print_int(int32_t num) {
    if (num < 0) {
        sys_putchar('-');
        num = -num;
    }
    char buf[12];
    int i = 0;
    if (num == 0) {
        sys_putchar('0');
        return;
    }
    uint32_t u = (uint32_t)num;
    while (u > 0) {
        buf[i++] = (char)('0' + (u % 10));
        u /= 10;
    }
    while (i > 0) {
        sys_putchar(buf[--i]);
    }
}

void prog_main(void) {
    char buf[32];
    sys_print("\n--- AkrylOS Calculator [CALC.PRG] ---\n");
    sys_print("Usage: <num> <+|-|*|/> <num> (type 'q' to exit)\n\n");

    while (1) {
        sys_print("calc>");
        int idx = 0;
        while (1) {
            char c = sys_getchar();
            if (c == '\n') {
                sys_putchar('\n');
                buf[idx] = '\0';
                break;
            } else if (c == '\b') {
                if (idx > 0) {
                    idx--;
                    sys_putchar('\b');
                }
            } else if (idx < 30) {
                buf[idx++] = c;
                sys_putchar(c);
            }
        }

        if (idx == 0) continue;
        if (buf[0] == 'q' || buf[0] == 'Q') {
            sys_putchar('\n');
            return;
        }

        int i = 0;
        while (buf[i] == ' ') i++;

        int32_t a = 0;
        while (buf[i] >= '0' && buf[i] <= '9') {
            a = a * 10 + (buf[i++] - '0');
        }

        while (buf[i] == ' ') i++;
        char op = buf[i++];
        while (buf[i] == ' ') i++;

        int32_t b = 0;
        while (buf[i] >= '0' && buf[i] <= '9') {
            b = b * 10 + (buf[i++] - '0');
        }

        if (op == '+') {
            sys_print("= "); print_int(a + b); sys_putchar('\n');
        } else if (op == '-') {
            sys_print("= "); print_int(a - b); sys_putchar('\n');
        } else if (op == '*') {
            sys_print("= "); print_int(a * b); sys_putchar('\n');
        } else if (op == '/') {
            if (b == 0) {
                sys_print("Error: Division by zero\n");
            } else {
                sys_print("= "); print_int(a / b); sys_putchar('\n');
            }
        } else {
            sys_print("Syntax error.\n");
        }
    }
}
