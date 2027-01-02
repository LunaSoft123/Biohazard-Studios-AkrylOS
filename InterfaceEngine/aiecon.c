#include <stdint.h>
#include "aiecon.h"

int lib_init(void) {
    AIECON->open_file    = openfiler_dialog;
    AIECON->msg_box      = dialog_msg;
    AIECON->choose_color = colorchoose_dialog;
    AIECON->show_help    = hlprdme_show;
    AIECON->magic        = AIECON_MAGIC;
    AIECON->show_about   = version_show;
    return 1;
}
