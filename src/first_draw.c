#include "first_draw.h"
#include "photo.h"

void first_draw() {
   setcolor(VGA_COLOR(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK));
    print("\n"
          "                          #####      ###             \n"
          "             #####         ######  #######           \n"
          "              ####          ###### #####             \n"
          "               ####          ###########             \n"
          "                ####          #########              \n");

    setcolor(VGA_COLOR(VGA_COLOR_LIGHT_BLUE, VGA_COLOR_BLACK));
    print("       ######################  ######       ##       \n"
          "     #########################  ######     ####      \n"
          "                                 ######    ####      \n"
          "             ######               #####   ####       \n"
          "            ######                 ####  ####        \n"
          "           ######                  ###  ####         \n");

    setcolor(VGA_COLOR(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK));
    print("################                       ############# \n"
          "###############                       ############## \n"
          " #############                       ####            \n"
          "       ######  ##                   ####             \n"
          "      ######  ####                 ####              \n"
          "     ######   #####                                  \n");

    setcolor(VGA_COLOR(VGA_COLOR_LIGHT_BLUE, VGA_COLOR_BLACK));
    print("     #####     #####  ########################       \n"
          "      ###       #####  #######################       \n"
          "       #       #######  #####################        \n");

    setcolor(VGA_COLOR(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK));
    print("              #########         ######               \n"
          "             ##### #####         ######              \n"
          "            #####   #####         ######             \n"
          "            ####     #####         #####             \n\n");

    setcolor(VGA_COLOR(VGA_COLOR_BLACK, VGA_COLOR_BLACK));
    print("\xDB ");

    setcolor(VGA_COLOR(VGA_COLOR_BLUE, VGA_COLOR_BLACK));
    print("\xDB ");

    setcolor(VGA_COLOR(VGA_COLOR_GREEN, VGA_COLOR_BLACK));
    print("\xDB ");

    setcolor(VGA_COLOR(VGA_COLOR_CYAN, VGA_COLOR_BLACK));
    print("\xDB ");

    setcolor(VGA_COLOR(VGA_COLOR_RED, VGA_COLOR_BLACK));
    print("\xDB ");

    setcolor(VGA_COLOR(VGA_COLOR_MAGENTA, VGA_COLOR_BLACK));
    print("\xDB ");

    setcolor(VGA_COLOR(VGA_COLOR_BROWN, VGA_COLOR_BLACK));
    print("\xDB ");
    
    setcolor(VGA_COLOR(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
    print("\xDB ");

    setcolor(VGA_COLOR(VGA_COLOR_DARK_GREY, VGA_COLOR_BLACK));
    print("\xDB ");

    setcolor(VGA_COLOR(VGA_COLOR_LIGHT_BLUE, VGA_COLOR_BLACK));
    print("\xDB ");

    setcolor(VGA_COLOR(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK));
    print("\xDB ");

    setcolor(VGA_COLOR(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK));
    print("\xDB ");

    setcolor(VGA_COLOR(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK));
    print("\xDB ");

    setcolor(VGA_COLOR(VGA_COLOR_LIGHT_MAGENTA, VGA_COLOR_BLACK));
    print("\xDB ");

    setcolor(VGA_COLOR(VGA_COLOR_LIGHT_BROWN, VGA_COLOR_BLACK));
    print("\xDB ");
    
    setcolor(VGA_COLOR(VGA_COLOR_WHITE, VGA_COLOR_BLACK));
    print("\xDB\n\n");

    vga_draw_pixels(840, 32, PHOTO_W, PHOTO_H, photo_pixels);

}