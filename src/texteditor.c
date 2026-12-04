#include <os.h>
#include "input.h"
#include "output.h"
#include "utils.h"
#include "menu.h"
#include "fileio.h"
#include "navigation.h"

#define DELAY_FIRST 60//~650 to 1300ms
#define DELAY_AFTER 6

/*	v18:
	- windows-style newline (\r \n) erkennen und optional benutzen (wahrscheinlich modus eines docs erkennen, alle ersetzen, beim speichern zurückschreiben)
	- alles auf tabs vorbereiten
	- settings fenster (zb mit checkboxen)
	v19:
	- code cleanen
	- cursorscreenrow/col glitches beheben:
		- delete bei chareingabe/paste: cursorscreenrow/col ändern
		- paste und cut stark überarbeiten (s.a.nächster punkt)
		- cursorscreenrow-rechnung bei paste, cut, delete einer auswahl neu schreiben
	v20:
	- tabs
	- undo/redo system designen und anpassungen vornehmen zur einfachen realisation

	wenn syscalls:
	- getcwd statt NU_Getdir oder so
    - unicode
    - verschieden grosse fonts
    - sonderzeichenpopup
	- usb

	- speicher wird gehortet aber nicht gemerkt dass schon alloziert! bei löschen kein realloc und keine var die allozierten speicher sich merkt!
		-> kein grosses problem weil speicher nur behalten nachdem nicht mehr nötig, kein leak
        -> merken, wie viel speicher alloziert
        -> komplett neues speichermanagement, das für tabs geeignet ist
    - cursorscreenfreie lösung? damit nicht probleme wie bei multilines
    - gui improvements
    - warnung falls an anderem ort im filesystem als in /documents/ -> weil absolute paths einfach zu erkennen
    - bei esc nur meldung anzeigen falls änderung seit letztem speichern
    - disp optimieren: fps sinkt von 100 auf 43 bei vollem bildschirm (kein echtes problem, höchstens energieverschwendung) (nur disp ist dafür verantwortlich!)
		-andere lösung: wirklich timer einsetzen für input stat zählervariablen -> kann schlafen bis etwas passiert (keypress)
	- nspireio anschauen: vl besser geeignet
    - nsdl anschauen vl.
    - scrollbalken
    - scrolling vl. mit swipen, oder so
    - option zum automatischen einfügen von leerzeichen statt tabs
    - ist editieren von files die '\0' enthalten nötig? würde nötig machen mem... statt str... und v.a. ____andere kontrolle der bufferlänge_____
    - vl optim: falls keine änderungen nichts dispen
    - main übersichtlicher machen (und zb verdopplung des codes eliminieren, der durch das menu oder shortcuts erreichbar ist)
    - filebrowser optimieren: fps sinkt rapide mit anzahl einträgen im aktuellen verzeichnis (auf 20 bei 20 einträgen) und vl auch wenn oberste nicht sichtbar
    - scrolling bei ctrl navigs konsistent mit os machen
    - reconsider auto-.txt adding
    - line numbers
    - syntax highlighting

*/

/*
mem:    0   |   1   |   2   |   ...
pos: 0      1       2       3       ...
*/

static int min_int(int a, int b){
    return a < b ? a : b;
}

int main(int argc, char* argv[]){
    assert_ndless_rev(797);
    cfg_register_fileext("txt", "nTxt");

    if(!init_display()){
        printf("LCD initialization failed\n");
        return 1;
    }

    uint8_t* scrbuf = (uint8_t*) malloc(screen_buffer_size());
    if(scrbuf == NULL){
		printf("malloc failed\n");
        return 1;
    }
    memset(scrbuf,0xFF,screen_buffer_size());

    FILE* file = NULL;
    char path[FILENAME_MAX+1];
    strcpy(path, argv[0]);
    *(strrchr(path,'/') + 1) = '\0';
    char savepath[256];
    savepath[0] = '\0';

    char* textbuffer = malloc(1024);
    if(textbuffer == NULL){
		printf("malloc failed\n");
        free(scrbuf);
        return 1;
    }
    textbuffer[0] = '\0';

    char inpbuf = '\0';
	uint8_t arrowbuf = 0;
    char blockkey = '\0';
    int delaycounter = DELAY_FIRST;

    int pos = 0;
    int selectionstart = 0;
    int selectionend = 0;

    int cursorscreenrow = 0;
    int cursorscreencol = 0;
    char* displinep;
    BOOL softnewline = FALSE;

    char* searchstr = NULL;

    char* clipboard = NULL;

	//if opened through file association
    if(argc >= 2){
        strcpy(savepath, argv[1]);
        file = fopen(savepath,"rb");
        if(file == NULL){
            free(textbuffer);
            free(scrbuf);
            return 1;
        }
        fseek(file, 0, SEEK_END);
        int filelen = ftell(file);
        rewind(file);
        free(textbuffer);
        textbuffer = malloc(filelen + 1024 - (filelen%1024));
        if(textbuffer == NULL){
            free(scrbuf);
            return 1;
        }
        fread(textbuffer, 1, filelen, file);
        fclose(file);
        printf("%i",filelen);
        textbuffer[filelen] = '\0';
    }

    int fps = 0;
    uint32_t oldtime = 0;

    while(1){
        if(oldtime != *(uint32_t*)0x90090000){
            oldtime = *(uint32_t*)0x90090000;
            printf("fps:%i\n",fps);
            fps = 0;
        }
        ++fps;

        msleep(10);//i.e. <= 100fps

        //disp
        present_screen(scrbuf);
        memset(scrbuf, 0xFF, screen_buffer_size());

        if(softnewline){
            displinep = getline(textbuffer, pos, cursorscreenrow);
            dispStringWithSelection(scrbuf, 0, 0, displinep, selectionstart - (displinep - textbuffer), selectionend - (displinep - textbuffer));
			dispCursor(scrbuf, pos-(displinep-textbuffer), displinep);
        }
        else{
            displinep = getline_nosoftbreak(textbuffer, pos, cursorscreenrow);
            dispStringWithSelection_nosoftbreak(scrbuf, displinep, pos - (displinep - textbuffer), cursorscreencol, selectionstart, selectionend);
			dispCursor_nosoftbreak(scrbuf, pos-(displinep-textbuffer), displinep, cursorscreencol);
        }
		
		//quit nTxt
		if(on_key_pressed() || isKeyPressed(KEY_NSPIRE_ESC)){
			wait_no_key_pressed();
			unsigned inp = show_msgbox_3b("", "Save Document?", "Yes", "No", "Cancel");
			if(inp == 1){
				if(strlen(savepath) == 0)
					file = fopen(strcat(path,"noname.txt.tns"),"ab");
				else
					file = fopen(savepath, "wb");
				fwrite(textbuffer,1,strlen(textbuffer),file);
				fclose(file);
				break;
			}
			if(inp == 2)
				break;
			wait_no_key_pressed();
		}
		
		//if buffer full, make it larger
		if(strlen(textbuffer) % 1024 == 1023){
			textbuffer = realloc(textbuffer, strlen(textbuffer) + 1 + 1024);
			if(textbuffer == NULL)
				break;
		}

		//open menu:
		if(isKeyPressed(KEY_NSPIRE_MENU) || isKeyPressed(KEY_NSPIRE_DOC)){
			const char* menuentries[] = {
				"Open    Ctrl+O",
				"Save    Ctrl+S",
				"Save as",
				"Change Text Wrapping Mode",
				""
			};
			int menuretval;
			menuretval = menu(scrbuf, menuentries);
			if(menuretval == -1)
				break;
			if(menuretval == 1){
				pos = 0;
				cursorscreenrow = 0;
				cursorscreencol = 0;
				if(open(scrbuf, path, savepath, &textbuffer) == 1){
					wait_no_key_pressed();
					show_msgbox("", "This file doesn't exist!");
					break;
				}
			}
			else if(menuretval == 2){
				if(save(scrbuf, path, savepath, textbuffer) == 1){
					wait_no_key_pressed();
					show_msgbox("", "File wasn't saved!");
				}
			}
			else if(menuretval == 3){
				if(saveAs(scrbuf, path, savepath, textbuffer) == 1){
					wait_no_key_pressed();
					show_msgbox("", "File wasn't saved!");
				}
			}
			else if(menuretval == 4){
				softnewline = !softnewline;
				pos = 0;
				cursorscreenrow = 0;
				cursorscreencol = 0;
				selectionstart = 0;
				selectionend = 0;
			}
			wait_no_key_pressed();
		}

		//open document:
		else if(isKeyPressed(KEY_NSPIRE_CTRL) && isKeyPressed(KEY_NSPIRE_O)){
			selectionstart = 0;
			selectionend = 0;
			pos = 0;
			cursorscreenrow = 0;
			cursorscreencol = 0;
			if(open(scrbuf, path, savepath, &textbuffer) == 1){
				wait_no_key_pressed();
				show_msgbox("", "This file doesn't exist!");
				break;
			}
			wait_no_key_pressed();
		}

		//saving:
		else if(isKeyPressed(KEY_NSPIRE_CTRL) && isKeyPressed(KEY_NSPIRE_S)){
			if(save(scrbuf, path, savepath, textbuffer) == 1){
				wait_no_key_pressed();
				show_msgbox("", "File wasn't saved!");
			}
			wait_no_key_pressed();
		}

		//copy:
		if(isKeyPressed(KEY_NSPIRE_CTRL) && isKeyPressed(KEY_NSPIRE_C)){
			if(selectionstart != selectionend){
				free(clipboard);
				clipboard = (char*) malloc(selectionend - selectionstart + 1);
				if(clipboard == NULL){
					fclose(file);
					file = fopen(strcat(path,"crashsave.txt.tns"),"ab");
					fwrite(textbuffer,1,strlen(textbuffer),file);
					fclose(file);
					printf("malloc failed\n");
					break;
				}
				memcpy(clipboard, textbuffer + selectionstart, selectionend - selectionstart);
				clipboard[selectionend - selectionstart] = '\0';
			}
			while(isKeyPressed(KEY_NSPIRE_C))
				idle();
		}

		//cut:
		if(isKeyPressed(KEY_NSPIRE_CTRL) && isKeyPressed(KEY_NSPIRE_X)){
			if(selectionstart != selectionend){
				free(clipboard);
				clipboard = (char*) malloc(selectionend - selectionstart + 1);
				if(clipboard == NULL){
					fclose(file);
					file = fopen(strcat(path,"crashsave.txt.tns"),"ab");
					fwrite(textbuffer,1,strlen(textbuffer),file);
					fclose(file);
					printf("malloc failed\n");
					break;
				}
				memcpy(clipboard, textbuffer + selectionstart, selectionend - selectionstart);
				clipboard[selectionend - selectionstart] = '\0';
				if(softnewline == TRUE && pos == selectionend)
					cursorscreenrow -= countsoftnewl(clipboard);
				else{
					cursorscreenrow -= countnewl(clipboard);
					cursorscreencol -= getw_nosoftbreak(textbuffer, selectionend) - get_column_position(textbuffer, selectionstart);
				}
				delselection(textbuffer, selectionstart, selectionend);
				pos = selectionstart;
				selectionend = selectionstart;
			}
			while(isKeyPressed(KEY_NSPIRE_X))
				idle();
		}

		//paste:
		if(isKeyPressed(KEY_NSPIRE_CTRL) && isKeyPressed(KEY_NSPIRE_V)){
			if(clipboard != NULL){
				if(selectionstart != selectionend){
					delselection(textbuffer, selectionstart, selectionend);
					selectionend = selectionstart;
					pos = selectionstart;
				}
				if(strlen(textbuffer) % 1024 + strlen(clipboard) > 1023)//allocate enough memory
					textbuffer = realloc(textbuffer, strlen(textbuffer) + strlen(clipboard) + 1024 - (strlen(textbuffer) + strlen(clipboard)) % 1024);
				insertstr(textbuffer, pos, clipboard);
				selectionstart += strlen(clipboard);
				selectionend = selectionstart;
				pos = selectionstart;
				if(softnewline == TRUE)
					cursorscreenrow += countsoftnewl(clipboard);
				else
					cursorscreenrow += countnewl(clipboard);
			}
			while(isKeyPressed(KEY_NSPIRE_V))
				idle();
		}

		//find
		if(isKeyPressed(KEY_NSPIRE_CTRL) && isKeyPressed(KEY_NSPIRE_F)){
			int inputlen;
			char* tmp;
			wait_no_key_pressed();
			inputlen = show_msg_user_input("Find", "Text to search for", "", &tmp);
			if(inputlen != -1){
				free(searchstr);
				searchstr = (char*) malloc(strlen(tmp) + 1);
				if(searchstr == NULL){
					fclose(file);
					file = fopen(strcat(path,"crashsave.txt.tns"),"ab");
					fwrite(textbuffer,1,strlen(textbuffer),file);
					fclose(file);
					printf("malloc failed\n");
					break;
				}
				strcpy(searchstr, tmp);
				free(tmp);
				if(case_insensitive_strstr(textbuffer, searchstr) != NULL){
					selectionstart = case_insensitive_strstr(textbuffer, searchstr) - textbuffer;
					selectionend = selectionstart + strlen(searchstr);
					pos = selectionend;
					cursorscreenrow = SCREEN_HEIGHT/CHAR_HEIGHT/2;
					if(softnewline == FALSE)
						cursorscreencol = getw_nosoftbreak(textbuffer, pos);
					if(cursorscreencol > SCREEN_WIDTH/CHAR_WIDTH)
						cursorscreencol = SCREEN_WIDTH/CHAR_WIDTH/2;
				}
				else
					show_msgbox("", "Not found");
			}
			wait_no_key_pressed();
		}

		//find next
		if(isKeyPressed(KEY_NSPIRE_CTRL) && !isKeyPressed(KEY_NSPIRE_SHIFT) && isKeyPressed(KEY_NSPIRE_G)){
			if(searchstr != NULL){
				char* tmp = case_insensitive_strstr(textbuffer + pos, searchstr);
				if(tmp == NULL){
					show_msgbox("", "Reached the end of the document");
					tmp = case_insensitive_strstr(textbuffer, searchstr);
				}
				if(tmp == NULL)
					show_msgbox("", "Not found in document");
				else{
					selectionstart = tmp - textbuffer;
					selectionend = selectionstart + strlen(searchstr);
					pos = selectionend;
					cursorscreenrow = SCREEN_HEIGHT/CHAR_HEIGHT/2;
					if(softnewline == FALSE)
						cursorscreencol = getw_nosoftbreak(textbuffer, pos);
					if(cursorscreencol > SCREEN_WIDTH/CHAR_WIDTH)
						cursorscreencol = SCREEN_WIDTH/CHAR_WIDTH/2;
				}
			}
			while(readc())
				idle();
		}

		//find previous
		if(isKeyPressed(KEY_NSPIRE_CTRL) && isKeyPressed(KEY_NSPIRE_SHIFT) && isKeyPressed(KEY_NSPIRE_G)){
			if(searchstr != NULL){
				char restore = textbuffer[selectionstart];
				textbuffer[selectionstart] = '\0';
				char* tmp = case_insensitive_strrstr(textbuffer, searchstr);
				textbuffer[selectionstart] = restore;
				if(tmp == NULL){
					wait_no_key_pressed();
					show_msgbox("", "Reached the start of the document");
					tmp = case_insensitive_strrstr(textbuffer, searchstr);//find last occurence in whole text
				}
				if(tmp == NULL)
					show_msgbox("", "Not found in document");
				else{
					selectionstart = tmp - textbuffer;
					selectionend = selectionstart + strlen(searchstr);
					pos = selectionend;
					cursorscreenrow = SCREEN_HEIGHT/CHAR_HEIGHT/2;
					if(softnewline == FALSE)
						cursorscreencol = getw_nosoftbreak(textbuffer, pos);
					if(cursorscreencol > SCREEN_WIDTH/CHAR_WIDTH)
						cursorscreencol = SCREEN_WIDTH/CHAR_WIDTH/2;
				}
			}
			while(readc())
				idle();
		}

		//select all:
		if(isKeyPressed(KEY_NSPIRE_CTRL) && isKeyPressed(KEY_NSPIRE_A)){
			selectionstart = 0;
			selectionend = strlen(textbuffer);
			pos = 0;
			cursorscreenrow = 0;
			cursorscreencol = 0;
			while(isKeyPressed(KEY_NSPIRE_A))
				idle();
		}

		//go to start of file
		if(isKeyPressed(KEY_NSPIRE_CTRL) && isKeyPressed(KEY_NSPIRE_7)){
			selectionstart = 0;
			pos = 0;
			cursorscreenrow = 0;
			cursorscreencol = 0;
			if(!isKeyPressed(KEY_NSPIRE_SHIFT))
				selectionend = 0;
			while(isKeyPressed(KEY_NSPIRE_7))
				idle();
		}

		//go to end of file
		if(isKeyPressed(KEY_NSPIRE_CTRL) && isKeyPressed(KEY_NSPIRE_1)){
			if(softnewline == TRUE)
				cursorscreenrow = countsoftnewl(textbuffer);
			else
				cursorscreenrow = countnewl(textbuffer);
			pos = strchr(textbuffer, '\0') - textbuffer;
			if(softnewline == FALSE)
				cursorscreencol = min_int(getw_nosoftbreak(textbuffer, pos), SCREEN_WIDTH/CHAR_WIDTH - 1);
			selectionend = pos;
			if(!isKeyPressed(KEY_NSPIRE_SHIFT))
				selectionstart = pos;
			while(isKeyPressed(KEY_NSPIRE_1))
				idle();
		}

		//pg up
		if(isKeyPressed(KEY_NSPIRE_CTRL) && isKeyPressed(KEY_NSPIRE_9)){
			int i;
			int oldpos = pos;
			if(softnewline == TRUE){
				int w = get_column_position(textbuffer, pos);
				for(i = 0; i < SCREEN_HEIGHT / CHAR_HEIGHT; i++)
					pos = prevline(textbuffer, pos);
				pos = gotow(textbuffer, pos, w);
			}
			else{
				int w = getw_nosoftbreak(textbuffer, pos);
				for(i = 0; i < SCREEN_HEIGHT/CHAR_HEIGHT; i++)
					pos = prevline_nosoftbreak(textbuffer, pos);
				pos = gotow_nosoftbreak(textbuffer, pos, w);
				if(w != getw_nosoftbreak(textbuffer, pos)){
					cursorscreencol -= w - getw_nosoftbreak(textbuffer, pos);
					if(cursorscreencol < 0)
						cursorscreencol = min_int(getw_nosoftbreak(textbuffer, pos), SCREEN_WIDTH/CHAR_WIDTH-1);
				}
			}
			update_selection(oldpos, pos, &selectionstart, &selectionend);
			while(isKeyPressed(KEY_NSPIRE_9))
				idle();
		}

		//pg down
		if(isKeyPressed(KEY_NSPIRE_CTRL) && isKeyPressed(KEY_NSPIRE_3)){
			int i;
			int oldpos = pos;
			if(softnewline == TRUE){
				int w = get_column_position(textbuffer, pos);
				for(i = 0; i < SCREEN_HEIGHT / CHAR_HEIGHT; i++)
					pos = nextline(textbuffer, pos);
				pos = gotow(textbuffer, pos, w);
			}
			else{
				int w = getw_nosoftbreak(textbuffer, pos);
				for(i = 0; i < SCREEN_HEIGHT / CHAR_HEIGHT; i++)
					pos = nextline_nosoftbreak(textbuffer, pos);
				pos = gotow_nosoftbreak(textbuffer, pos, w);
				if(w != getw_nosoftbreak(textbuffer, pos)){
					cursorscreencol -= w - getw_nosoftbreak(textbuffer, pos);
					if(cursorscreencol < 0)
						cursorscreencol = min_int(getw_nosoftbreak(textbuffer, pos), SCREEN_WIDTH/CHAR_WIDTH-1);
				}
			}
			update_selection(oldpos, pos, &selectionstart, &selectionend);
			while(isKeyPressed(KEY_NSPIRE_3))
				idle();
		}

		//home
		if(isKeyPressed(KEY_NSPIRE_CTRL) && isKeyPressed(KEY_NSPIRE_LEFT)){
			cursorscreencol = 0;
			if(softnewline == TRUE)
				pos = currentline(textbuffer, pos);
			else
				pos = currentline_nosoftbreak(textbuffer, pos);
			selectionstart = pos;
			if(!isKeyPressed(KEY_NSPIRE_SHIFT))
				selectionend = pos;
			while(isKeyPressed(KEY_NSPIRE_LEFT))
				idle();
		}

		//end
		if(isKeyPressed(KEY_NSPIRE_CTRL) && isKeyPressed(KEY_NSPIRE_RIGHT)){
			if(softnewline){
				if((pos = checkednextline(textbuffer, pos) - 1) == -1)//if in last line
					pos = strlen(textbuffer);
				//uncomment if you want cursor before first char of next line instead of before last char of current line:
				//else if(textbuffer[pos] != '\n')
				//    pos++;
			}
			else{
				if((pos = checkednextline_nosoftbreak(textbuffer, pos) - 1) == -1)
					pos = strlen(textbuffer);
				cursorscreencol = min_int(getw_nosoftbreak(textbuffer, pos), SCREEN_WIDTH/CHAR_WIDTH - 1);
			}
			selectionend = pos;
			if(!isKeyPressed(KEY_NSPIRE_SHIFT))
				selectionstart = pos;
			while(isKeyPressed(KEY_NSPIRE_RIGHT))
				idle();
		}

		//input(first:alphanum/newline/tab/del, second:arrows):
		inpbuf = readc();
		if(inpbuf != '\0' && (inpbuf != blockkey || !delaycounter)){//if key hasn't been released and repeated keypress delay isn't over, ignore keypress
			if(inpbuf != blockkey)//if they're the same, this means the key has been hold down and is now read for the 2nd time, so use a shorter delay
				delaycounter = DELAY_FIRST;
			else
				delaycounter = DELAY_AFTER;
			blockkey = inpbuf;
			if(selectionstart != selectionend){
				delselection(textbuffer, selectionstart, selectionend);
				pos = selectionstart;
				selectionend = selectionstart;
			}
			else if(inpbuf == '\b'){//else if because if there was a selection, it's already deleted -> do nothing more
				if(strlen(textbuffer) != 0 && pos != 0){
					pos--;
					selectionstart = pos;
					selectionend = pos;
					char tmp;
					if((tmp = delchar(textbuffer, pos+1)) == '\n'){
						cursorscreenrow--;
						if(softnewline == FALSE)
							cursorscreencol = getw_nosoftbreak(textbuffer, pos);
						if(cursorscreencol > SCREEN_WIDTH/CHAR_WIDTH)
							cursorscreencol = SCREEN_WIDTH/CHAR_WIDTH/2;
					}
					else if(tmp == '\t'){
						if(softnewline == FALSE)
							cursorscreencol -= TAB_WIDTH - getw_nosoftbreak(textbuffer, pos) % TAB_WIDTH;
					}
					else
						cursorscreencol--;
				}
			}
			if(inpbuf != '\b'){
				if(inpbuf == '\n'){
					cursorscreenrow++;
					cursorscreencol = 0;
				}
				else if(inpbuf == '\t'){
					if(softnewline == FALSE)
						cursorscreencol += TAB_WIDTH - getw_nosoftbreak(textbuffer, pos) % TAB_WIDTH;
				}
				else
					cursorscreencol++;
				insert(textbuffer, pos, inpbuf);
				pos++;
				selectionstart = pos;
				selectionend = pos;
			}
		}
		else if((arrowbuf = readarrow()) != 0){
			if(arrowbuf != blockkey || !delaycounter){
				if(arrowbuf != blockkey)
					delaycounter = DELAY_FIRST;
				else
					delaycounter = DELAY_AFTER;
				blockkey = arrowbuf;
				if(arrowbuf == ARROW_RIGHT_NUM){
					if((size_t)pos < strlen(textbuffer)){
						if(textbuffer[pos] == '\n'){
							cursorscreenrow++;
							cursorscreencol = 0;
						}
						else if(textbuffer[pos] == '\t'){
							if(softnewline == TRUE)
								cursorscreencol += TAB_WIDTH - get_column_position(textbuffer, pos) % TAB_WIDTH;
							else
								cursorscreencol += TAB_WIDTH - getw_nosoftbreak(textbuffer, pos) % TAB_WIDTH;
						}
						else
							cursorscreencol++;
						update_selection(pos, pos+1, &selectionstart, &selectionend);
						pos++;
					}
				}
				else if(arrowbuf == ARROW_LEFT_NUM){
					if(pos > 0){
						pos--;
						if(textbuffer[pos] == '\n'){
							cursorscreenrow--;
							cursorscreencol = getw_nosoftbreak(textbuffer, pos);
						}
						else if(textbuffer[pos] == '\t'){
							if(softnewline == TRUE)
								cursorscreencol -= TAB_WIDTH - get_column_position(textbuffer, pos) % TAB_WIDTH;
							else
								cursorscreencol -= TAB_WIDTH - getw_nosoftbreak(textbuffer, pos) % TAB_WIDTH;
						}
						else
							cursorscreencol--;
						update_selection(pos+1, pos, &selectionstart, &selectionend);
					}
				}
				else if(arrowbuf == ARROW_UP_NUM){
					if(softnewline){
						if(currentline(textbuffer, pos) != 0){//if cursor not in first line of file
							cursorscreenrow--;
							update_selection(pos, go_up(textbuffer, pos), &selectionstart, &selectionend);
							pos = go_up(textbuffer, pos);
						}
					}
					else{
						if(currentline_nosoftbreak(textbuffer, pos) != 0){
							cursorscreenrow--;
							update_selection(pos, go_up_nosoftbreak(textbuffer, pos), &selectionstart, &selectionend);
							cursorscreencol -= getw_nosoftbreak(textbuffer, pos) - getw_nosoftbreak(textbuffer, go_up_nosoftbreak(textbuffer, pos));
							pos = go_up_nosoftbreak(textbuffer, pos);
						}
					}
				}
				else if(arrowbuf == ARROW_DOWN_NUM){
					if(softnewline){
						if(checkednextline(textbuffer, pos) != 0){//if cursor not in last line of file
							cursorscreenrow++;
							update_selection(pos, go_down(textbuffer, pos), &selectionstart, &selectionend);
							pos = go_down(textbuffer, pos);
						}
					}
					else{
						if(checkednextline_nosoftbreak(textbuffer, pos) != 0){//if cursor not in last line of file
							cursorscreenrow++;
							update_selection(pos, go_down_nosoftbreak(textbuffer, pos), &selectionstart, &selectionend);
							cursorscreencol -= getw_nosoftbreak(textbuffer, pos) - getw_nosoftbreak(textbuffer, go_down_nosoftbreak(textbuffer, pos));
							pos = go_down_nosoftbreak(textbuffer, pos);
						}

					}
				}
			}
		}
		
		if(!any_key_pressed())//if no key pressed <==> if key released
			blockkey = '\0';
		if(delaycounter)
			delaycounter--;


		if(cursorscreenrow < 0)
			cursorscreenrow = 0;
		if(cursorscreenrow >= SCREEN_HEIGHT/CHAR_HEIGHT)
			cursorscreenrow = SCREEN_HEIGHT/CHAR_HEIGHT - 1;

		if(cursorscreencol < 0)
			cursorscreencol = 0;
		if(cursorscreencol >= SCREEN_WIDTH/CHAR_WIDTH)
			cursorscreencol = SCREEN_WIDTH/CHAR_WIDTH - 1;
    }
    free(searchstr);//note: free does nothing if nullpointer passed -> no check needed
    free(clipboard);
    free(textbuffer);
    free(scrbuf);
    refresh_osscr();
    return 0;
}
