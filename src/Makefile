GCC = nspire-gcc
LD = nspire-ld
GENZEHN = genzehn
GCCFLAGS = -Os -Wall -Wextra -marm
LDFLAGS =
ZEHNFLAGS = --name "nTxt17"
EXE = nTxt17
OBJS = texteditor.o input.o output.o utils.o menu.o fileio.o navigation.o filebrowser.o
DISTDIR = .
vpath %.tns $(DISTDIR)
vpath %.elf $(DISTDIR)

all: $(EXE).tns

%.o: %.c
	$(GCC) $(GCCFLAGS) -c $< -o $@

$(EXE).elf: $(OBJS)
	mkdir -p $(DISTDIR)
	$(LD) $^ -o $@ $(LDFLAGS)

$(EXE).tns: $(EXE).elf
	$(GENZEHN) --input $^ --output $@.zehn $(ZEHNFLAGS)
	make-prg $@.zehn $@
	rm $@.zehn

clean:
	rm -f $(OBJS) $(DISTDIR)/$(EXE).tns $(DISTDIR)/$(EXE).elf $(DISTDIR)/$(EXE).tns.zehn
