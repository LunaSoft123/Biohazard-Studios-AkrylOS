#include <stdint.h>
#include "../../../Akrylkernel/systable.h"
#include "../../../Akrylkernel/akrylver.h"
#include "../../../InterfaceEngine/aieapi.h"
#include "../../../SystemResources/sysres.h"
#include "../setosui.h"

static void str_copy(char* dst, const char* src, int max_len) {
    int i = 0;
    while (src && src[i] && i < max_len - 1) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static void get_cpu_brand_user(char out[49]) {
    uint32_t eax, ebx, ecx, edx;

    __asm__ __volatile__("cpuid"
                         : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx)
                         : "a"(0x80000000));

    if (eax >= 0x80000004) {
        uint32_t* ptr = (uint32_t*)out;
        for (uint32_t leaf = 0x80000002; leaf <= 0x80000004; leaf++) {
            __asm__ __volatile__("cpuid"
                                 : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx)
                                 : "a"(leaf));
            *ptr++ = eax;
            *ptr++ = ebx;
            *ptr++ = ecx;
            *ptr++ = edx;
        }
        out[48] = '\0';

        int shift = 0;
        while (out[shift] == ' ') shift++;
        if (shift > 0) {
            int j = 0;
            while (out[shift + j]) {
                out[j] = out[shift + j];
                j++;
            }
            out[j] = '\0';
        }
        return;
    }

    __asm__ __volatile__("cpuid"
                         : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx)
                         : "a"(0));
    *(uint32_t*)&out[0] = ebx;
    *(uint32_t*)&out[4] = edx;
    *(uint32_t*)&out[8] = ecx;
    out[12] = '\0';
}

static void format_ram_str(uint32_t mb, char out[32]) {
    int p = 0;
    if (mb == 0) {
        out[p++] = '0';
    } else {
        char tmp[12];
        int n = 0;
        while (mb > 0 && n < 11) {
            tmp[n++] = (char)('0' + (mb % 10));
            mb /= 10;
        }
        while (n > 0) {
            out[p++] = tmp[--n];
        }
    }
    out[p++] = ' '; out[p++] = 'M'; out[p++] = 'B';
    out[p++] = ' '; out[p++] = 'R'; out[p++] = 'A'; out[p++] = 'M';
    out[p] = '\0';
}

typedef struct {
    int lbl[6];
    char cpu_brand[49];
    char ram_str[32];
    char vid_str[40];
} SysInfoPage;

static void update_tab(int win, int tab, const SysInfoPage* p) {
    if (tab == 0) {
        AIELIB->set_control_text(win, p->lbl[0], "System:");
        AIELIB->set_control_text(win, p->lbl[1], AKRYLOS_FULL_VER);
        AIELIB->set_control_text(win, p->lbl[2], "Architecture: x86");
        AIELIB->set_control_text(win, p->lbl[3], "Environment:");
        AIELIB->set_control_text(win, p->lbl[4], "InterfaceEngine GUI");
        AIELIB->set_control_text(win, p->lbl[5], "");
    } else {
        AIELIB->set_control_text(win, p->lbl[0], "Processor:");
        AIELIB->set_control_text(win, p->lbl[1], p->cpu_brand);
        AIELIB->set_control_text(win, p->lbl[2], "Memory:");
        AIELIB->set_control_text(win, p->lbl[3], p->ram_str);
        AIELIB->set_control_text(win, p->lbl[4], "Display Adapter:");
        AIELIB->set_control_text(win, p->lbl[5], p->vid_str);
    }

    if (AIELIB->invalidate_window) {
        AIELIB->invalidate_window(win);
    }
}

int lib_init(void) {
    if (!SETOSUI || SETOSUI->magic != SETOSUI_MAGIC || !SETOSUI->create) return 0;

    const char* tabs[] = { "General", "Hardware" };
    SetOsSheet sheet;
    if (!SETOSUI->create(&sheet, "System Properties", tabs, 2)) return 0;

    if (SYSRES && SYSRES->magic == SYSRES_MAGIC && SYSRES->get_sprite && AIELIB->add_image) {
        const SysSprite* lgo = SYSRES->get_sprite(SYS_ICON_LGO);
        if (lgo && lgo->loaded) {
            AIELIB->add_image(sheet.win, 24, 44, lgo->width, lgo->height, lgo->pixels, lgo->width, lgo->height);
        }
    }
    AIELIB->add_label(sheet.win, 74, 50, AKRYLOS_FULL_VER);

    SysInfoPage page;
    get_cpu_brand_user(page.cpu_brand);
    uint32_t ram_mb = (SYS_TABLE) ? SYS_TABLE->total_ram_mb : 0;
    format_ram_str(ram_mb, page.ram_str);

    if (SYS_TABLE && SYS_TABLE->disp_name[0]) {
        str_copy(page.vid_str, SYS_TABLE->disp_name, sizeof(page.vid_str));
    } else {
        str_copy(page.vid_str, "Unknown", sizeof(page.vid_str));
    }

    page.lbl[0] = AIELIB->add_label(sheet.win, 24, 102, "");
    page.lbl[1] = AIELIB->add_label(sheet.win, 36, 124, "");
    page.lbl[2] = AIELIB->add_label(sheet.win, 24, 158, "");
    page.lbl[3] = AIELIB->add_label(sheet.win, 36, 180, "");
    page.lbl[4] = AIELIB->add_label(sheet.win, 24, 214, "");
    page.lbl[5] = AIELIB->add_label(sheet.win, 36, 236, "");

    update_tab(sheet.win, 0, &page);
    AIELIB->show_window(sheet.win);

    while (1) {
        int evt = SETOSUI->poll(&sheet);
        if (evt == SETOS_EVT_TAB) {
            update_tab(sheet.win, sheet.active_tab, &page);
        } else if (evt == SETOS_EVT_OK || evt == SETOS_EVT_CANCEL || evt == SETOS_EVT_CLOSE) {
            break;
        }
        __asm__ __volatile__("hlt");
    }

    return 1;
}
