GCC = nspire-gcc
LD = nspire-ld-bflt
GCCFLAGS = -Os -Wall -Wextra -marm
LDFLAGS =
EXE = nTxt17.tns
OBJS = texteditor.o input.o output.o utils.o menu.o fileio.o navigation.o filebrowser.o
DISTDIR = .
vpath %.tns $(DISTDIR)

all: $(EXE)

%.o: %.c
	$(GCC) $(GCCFLAGS) -c $<

$(EXE): $(OBJS)
	mkdir -p $(DISTDIR)
	$(LD) $(LDFLAGS) $^ -o $(DISTDIR)/$@

clean:
	rm -f *.o *.elf
	rm -f $(DISTDIR)/$(EXE)
