#include "hal.h"
#include "../systable.h"

void hal_init(void) {
    hal_cli();
    hal_pic_remap();
    hal_idt_init();

    SYS_TABLE->hal_reboot      = hal_reboot;
    SYS_TABLE->hal_shutdown    = hal_shutdown;
    SYS_TABLE->ata_read_sector = hal_ata_read_sector;
    SYS_TABLE->idt_set_gate    = hal_idt_set_gate;
    SYS_TABLE->ata_identify    = hal_ata_identify;
    SYS_TABLE->ata_read_sector = hal_ata_read_sector;

}
