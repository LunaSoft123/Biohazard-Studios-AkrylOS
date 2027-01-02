#ifndef LOGAKLIB_H
#define LOGAKLIB_H

#include <stdint.h>

#define LOGAKLIB_MAGIC      0x4C47414B // 'LGAK'
#define LOGAKLIB_TABLE_ADDR 0x00000C00

typedef struct {
    uint32_t magic;
    int session_id; // 0 = system/logon (LOGONSRV), 1 = user session
    int logoff_requested; // Request flag to log off back to the login screen
    int server_running; // Protect against running a second instance of LOGONSRV.PRG
    void (*run_session_loop)(void);
    int (*show_logon)(void);
    void (*show_shutdown_progress)(void);
    void (*show_safe_shutdown)(void);
    void (*request_logoff)(void);
    char current_user[16]; // "System" or username
    char profile_dir[64]; // "C:\\AKRYLOS\\SYSPROF" or "C:\\USERS\\<NAME>"
    int power_action; // 0 = none, 1 = Restart, 2 = Shut Down
} LogakLibTable;



#define LOGAKLIB ((LogakLibTable*)LOGAKLIB_TABLE_ADDR)

#endif
