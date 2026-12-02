#include "vga.h"
#include "first_draw.h"
#include "terminal.h"
#include "fs.h"
#include "vbe.h"

void kernel_main(void) {
    clear();

    disable_cursor();

    fs_init();

    vbe_init(1024, 768, 32);

    terminal();
}
