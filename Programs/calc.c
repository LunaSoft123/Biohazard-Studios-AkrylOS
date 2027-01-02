#include <stdint.h>
#include "../InterfaceEngine/aieapi.h"

#define MAX_EXPR 60

static const char* expr_ptr;
static int calc_error;

static void skip_spaces(void) {
    while (*expr_ptr == ' ' || *expr_ptr == '\t') expr_ptr++;
}

static int32_t parse_expr(void);

static int32_t parse_factor(void) {
    skip_spaces();
    if (*expr_ptr == '+') {
        expr_ptr++;
        return parse_factor();
    }
    if (*expr_ptr == '-') {
        expr_ptr++;
        return -parse_factor();
    }
    if (*expr_ptr == '(') {
        expr_ptr++;
        int32_t val = parse_expr();
        skip_spaces();
        if (*expr_ptr == ')') {
            expr_ptr++;
        } else {
            calc_error = 1;
        }
        return val;
    }
    if (*expr_ptr >= '0' && *expr_ptr <= '9') {
        int32_t val = 0;
        while (*expr_ptr >= '0' && *expr_ptr <= '9') {
            val = val * 10 + (*expr_ptr - '0');
            expr_ptr++;
        }
        return val;
    }
    calc_error = 1;
    return 0;
}

static int32_t parse_term(void) {
    int32_t left = parse_factor();
    while (!calc_error) {
        skip_spaces();
        char op = *expr_ptr;
        if (op != '*' && op != '/' && op != '%') break;
        expr_ptr++;

        int32_t right = parse_factor();
        if (calc_error) return 0;

        if (op == '*') {
            left *= right;
        } else if (op == '/') {
            if (right == 0) {
                calc_error = 2;
                return 0;
            }
            left /= right;
        } else {
            if (right == 0) {
                calc_error = 2;
                return 0;
            }
            left %= right;
        }
    }
    return left;
}

static int32_t parse_expr(void) {
    int32_t left = parse_term();
    while (!calc_error) {
        skip_spaces();
        char op = *expr_ptr;
        if (op != '+' && op != '-') break;
        expr_ptr++;

        int32_t right = parse_term();
        if (calc_error) return 0;

        if (op == '+') left += right;
        else left -= right;
    }
    return left;
}

static void int32_to_str(int32_t val, char* out) {
    int idx = 0;
    uint32_t uval;
    if (val < 0) {
        out[idx++] = '-';
        uval = (uint32_t)(-(val + 1)) + 1;
    } else {
        uval = (uint32_t)val;
    }

    char tmp[16];
    int t = 0;
    if (uval == 0) {
        tmp[t++] = '0';
    } else {
        while (uval > 0) {
            tmp[t++] = (char)('0' + (uval % 10));
            uval /= 10;
        }
    }
    while (t > 0) {
        out[idx++] = tmp[--t];
    }
    out[idx] = '\0';
}

int prog_main(void) {
    while (AIELIB->magic != AIELIB_MAGIC || !AIELIB->create_window) {
        __asm__ __volatile__("hlt");
    }

    int win = AIELIB->create_window("Calculator", 220, 90, 212, 232);
    if (win < 0) return 1;

    if (AIELIB->set_window_buttons) {
        AIELIB->set_window_buttons(win, AIE_WIN_CLOSE | AIE_WIN_MINIMIZE);
    }

    int edit_id = AIELIB->add_edit(win, 10, 10, 184, 24, "0");

    static const char labels[20][4] = {
        "C", "(", ")", "<-",
        "7", "8", "9", "/",
        "4", "5", "6", "*",
        "1", "2", "3", "-",
        "0", "%", "=", "+"
    };

    int btn_ids[20];
    for (int r = 0; r < 5; r++) {
        for (int c = 0; c < 4; c++) {
            int idx = r * 4 + c;
            btn_ids[idx] = AIELIB->add_button(win, 10 + c * 47, 42 + r * 31, 43, 27, labels[idx]);
        }
    }

    AIELIB->show_window(win);

    char line[MAX_EXPR];
    int len = 0;
    int has_result = 0;
    line[0] = '\0';

    while (AIELIB->is_window_open(win)) {
        int clicked = AIELIB->get_clicked_control(win);
        if (clicked >= 0) {
            int btn = -1;
            for (int i = 0; i < 20; i++) {
                if (btn_ids[i] == clicked) {
                    btn = i;
                    break;
                }
            }

            if (btn == 0) { // C
                len = 0;
                line[0] = '\0';
                has_result = 0;
                AIELIB->set_control_text(win, edit_id, "0");
            } else if (btn == 3) { // <-
                if (has_result) {
                    len = 0;
                    line[0] = '\0';
                    has_result = 0;
                    AIELIB->set_control_text(win, edit_id, "0");
                } else if (len > 0) {
                    len--;
                    line[len] = '\0';
                    AIELIB->set_control_text(win, edit_id, len > 0 ? line : "0");
                }
            } else if (btn == 18) { // =
                if (len > 0) {
                    expr_ptr = line;
                    calc_error = 0;
                    int32_t res = parse_expr();
                    skip_spaces();

                    if (calc_error == 2) {
                        AIELIB->set_control_text(win, edit_id, "Div by zero");
                        len = 0;
                        line[0] = '\0';
                        has_result = 1;
                    } else if (calc_error != 0 || *expr_ptr != '\0') {
                        AIELIB->set_control_text(win, edit_id, "Syntax error");
                        len = 0;
                        line[0] = '\0';
                        has_result = 1;
                    } else {
                        int32_to_str(res, line);
                        len = 0;
                        while (line[len]) len++;
                        has_result = 1;
                        AIELIB->set_control_text(win, edit_id, line);
                    }
                }
            } else if (btn >= 0) {
                char ch = labels[btn][0];
                if (has_result && ch >= '0' && ch <= '9') {
                    len = 0;
                    line[0] = '\0';
                }
                has_result = 0;
                if (len < MAX_EXPR - 1) {
                    line[len++] = ch;
                    line[len] = '\0';
                    AIELIB->set_control_text(win, edit_id, line);
                }
            }
        }
        __asm__ __volatile__("hlt");
    }

    return 0;
}
