#include <stdint.h>
#include "systable.h"
#include "../InterfaceEngine/aieapi.h"
#include "../InterfaceEngine/aielib.h"
#include "../Programs/LogonService/logaklib.h"

#define SYSRES_PATH   "C:\\AKRYLOS\\SYSRES.LBA"
#define AIELIB_PATH   "C:\\AKRYLOS\\AIELIB.LBA"
#define AIECON_PATH   "C:\\AKRYLOS\\AIECON.LBA"
#define AKRNLIB_PATH  "C:\\AKRYLOS\\AKRNLIB.LBA"
#define LOGAKLIB_PATH "C:\\AKRYLOS\\LOGAKLIB.LBA"
#define AIESRV_PATH   "C:\\AKRYLOS\\AIESRV.PRG"
#define LOGONSRV_PATH "C:\\AKRYLOS\\LOGONSRV.PRG"

static int current_session_id = -1; // -1 = OS initialization outside sessions

static int check_file_present(const char* path) {
    if (!SYS_TABLE || !SYS_TABLE->fs_read_file || !path) return 0;
    uint8_t probe[16];
    uint32_t out_sz = 0;
    if (!SYS_TABLE->fs_read_file(path, probe, sizeof(probe), &out_sz)) return 0;
    return out_sz > 0;
}

static void sesmgr_panic_reboot(const char* missing_path) {
    if (SYS_TABLE->bootdisp_bugcheck_init) {
        SYS_TABLE->bootdisp_bugcheck_init();
    } else if (SYS_TABLE->bootdisp_text_init) {
        SYS_TABLE->bootdisp_text_init();
    }

    if (SYS_TABLE->bootdisp_print) {
        SYS_TABLE->bootdisp_print("SESSION MANAGER CRITICAL ERROR\n\n", 0x0F);
        SYS_TABLE->bootdisp_print("Missing or corrupted system file:\n  ", 0x07);
        SYS_TABLE->bootdisp_print(missing_path, 0x0E);
        SYS_TABLE->bootdisp_print("\n\nSystem will automatically reboot...", 0x0F);
    }

    if (SYS_TABLE->time_get) {
        uint8_t h = 0, m = 0, s = 0, last_s = 255;
        int elapsed = 0;
        while (elapsed <= 5) {
            SYS_TABLE->time_get(&h, &m, &s);
            if (s != last_s) {
                last_s = s;
                elapsed++;
            }
            __asm__ __volatile__("hlt");
        }
    } else {
        for (volatile uint32_t i = 0; i < 800000000U; i++) {
            __asm__ __volatile__("nop");
        }
    }

    if (SYS_TABLE->hal_reboot) {
        SYS_TABLE->hal_reboot();
    }

    while (1) {
        __asm__ __volatile__("cli; hlt");
    }
}

/* No session phase: checking system files and loading base libraries (.LBA) */
static void sesmgr_boot_init(void) {
    current_session_id = -1;

    static const char* const required_files[] = {
        AIELIB_PATH,
        SYSRES_PATH,
        AIECON_PATH,
        AKRNLIB_PATH,
        LOGAKLIB_PATH,
        AIESRV_PATH,
        LOGONSRV_PATH
    };

    for (uint32_t i = 0; i < sizeof(required_files) / sizeof(required_files[0]); i++) {
        if (!check_file_present(required_files[i])) {
            sesmgr_panic_reboot(required_files[i]);
        }
    }

    static const char* const libs[] = {
        AIELIB_PATH,
        SYSRES_PATH,
        AIECON_PATH,
        LOGAKLIB_PATH
    };

    for (uint32_t i = 0; i < sizeof(libs) / sizeof(libs[0]); i++) {
        if (!SYS_TABLE->mod_load_exec(libs[i])) {
            sesmgr_panic_reboot(libs[i]);
        }
    }
}

/* Session 0: Graphical Server and Logon Service (LOGONSRV.PRG) */
static void sesmgr_start_session0(void) {
    current_session_id = 0;

    if (SYS_TABLE->spawn_prog) {
        if (SYS_TABLE->spawn_prog(AIESRV_PATH) < 0)   sesmgr_panic_reboot(AIESRV_PATH);
        if (SYS_TABLE->spawn_prog(LOGONSRV_PATH) < 0) sesmgr_panic_reboot(LOGONSRV_PATH);
    }
}

/* Check if there is at least one user folder in C:\USERS */
static int sesmgr_has_user_profiles(void) {
    if (!SYS_TABLE || !SYS_TABLE->fs_list_entry) return 0;
    char name[13];
    uint8_t attr = 0;
    uint32_t size = 0;
    for (uint32_t idx = 0; idx < 64; idx++) {
        if (!SYS_TABLE->fs_list_entry("C:\\USERS", idx, name, &attr, &size)) {
            break;
        }
        if (name[0] == '.') continue;
        if (attr & 0x10) {
            return 1;
        }
    }
    return 0;
}

/* Session 1: User session (strictly from C:\USERS, without SYSPROF) */
static int sesmgr_start_session1(void) {
    if (!sesmgr_has_user_profiles()) {
        current_session_id = 0;
        if (LOGAKLIB && LOGAKLIB->magic == LOGAKLIB_MAGIC) {
            LOGAKLIB->session_id = 0;
        }
        return 0;
    }
    current_session_id = 1;
    return 1;
}

static void sesmgr_wait_sec(int sec) {
    if (SYS_TABLE && SYS_TABLE->time_get) {
        uint8_t h = 0, m = 0, s = 0, last_s = 255;
        int elapsed = 0;
        while (elapsed <= sec) {
            SYS_TABLE->time_get(&h, &m, &s);
            if (s != last_s) {
                last_s = s;
                elapsed++;
            }
            __asm__ __volatile__("hlt");
        }
    } else {
        for (volatile uint32_t i = 0; i < 600000000U * (uint32_t)sec; i++) {
            __asm__ __volatile__("nop");
        }
    }
}

void sesmgr_main(void) {
    if (!SYS_TABLE || SYS_TABLE->magic != SYS_TABLE_MAGIC || !SYS_TABLE->mod_load_exec) {
        while (1) {
            __asm__ __volatile__("cli; hlt");
        }
    }

    sesmgr_boot_init();
    sesmgr_start_session0();

    int aiesrv_was_running = 0;

    while (1) {
        /* 1. Synchronize Session 0 <-> Session 1 with LOGAKLIB / LOGONSRV */
        if (LOGAKLIB && LOGAKLIB->magic == LOGAKLIB_MAGIC) {
            if (LOGAKLIB->session_id == 1 && !LOGAKLIB->logoff_requested) {
                if (current_session_id != 1) {
                    sesmgr_start_session1();
                }
            } else {
                if (current_session_id != 0) {
                    current_session_id = 0;
                }
            }

            /* LOGONSRV restart is allowed ONLY in Session 0 */
            if (current_session_id == 0 && !LOGAKLIB->server_running && SYS_TABLE->spawn_prog) {
                sesmgr_wait_sec(1);
                SYS_TABLE->spawn_prog(LOGONSRV_PATH);
            }
        }

        /* 2. Launch programs from the desk->launch_path queue and watchdog restart of AIESRV */
        if (AIELIB && AIELIB->magic == AIELIB_MAGIC && AIELIB->get_desktop) {
            AieDesktopState* desk = (AieDesktopState*)AIELIB->get_desktop();
            if (desk) {
                if (desk->server_running) {
                    aiesrv_was_running = 1;
                } else if (aiesrv_was_running && SYS_TABLE->spawn_prog) {
                    /* AIESRV was forced to terminate -> wait 1 sec and restart */
                    aiesrv_was_running = 0;
                    sesmgr_wait_sec(1);
                    SYS_TABLE->spawn_prog(AIESRV_PATH);
                }

                if (desk->launch_path[0] != '\0') {
                    char path[64];
                    for (int i = 0; i < 64; i++) {
                        path[i] = desk->launch_path[i];
                        desk->launch_path[i] = '\0';
                        if (path[i] == '\0') break;
                    }
                    if (SYS_TABLE->spawn_prog) {
                        SYS_TABLE->spawn_prog(path);
                    }
                }
            }
        }
        __asm__ __volatile__("hlt");
    }
}
