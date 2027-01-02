#ifndef DIALOG_H
#define DIALOG_H

#define DLG_BTN_OK        0
#define DLG_BTN_OKCANCEL  1
#define DLG_BTN_YESNO     2

#define DLG_RES_NONE      0
#define DLG_RES_OK        1
#define DLG_RES_CANCEL    2
#define DLG_RES_YES       3
#define DLG_RES_NO        4

int dialog_msg(const char* title, const char* text, int buttons);

#endif
