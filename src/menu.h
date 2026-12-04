#ifndef _MENU_H_
#define _MENU_H_

int dispMenu(void* scrbuf, int x, int y, const char* menuentries[], int selected);//returns number of items in menu

int menu(void* scrbuf, const char* menuentries[]);//displays a menu with the passed entries, returns the number of the selected element (or 0 if closed)

#endif
