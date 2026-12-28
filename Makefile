CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra
PREFIX ?= /usr/local
MANDIR ?= $(PREFIX)/share/man

kanafall: kanafall.c
	$(CC) -std=c99 $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ kanafall.c

install: kanafall
	install -d "$(DESTDIR)$(PREFIX)/bin" "$(DESTDIR)$(MANDIR)/man1"
	install -m 755 kanafall "$(DESTDIR)$(PREFIX)/bin/kanafall"
	install -m 644 kanafall.1 "$(DESTDIR)$(MANDIR)/man1/kanafall.1"

uninstall:
	rm -f "$(DESTDIR)$(PREFIX)/bin/kanafall" "$(DESTDIR)$(MANDIR)/man1/kanafall.1"

check: kanafall
	python3 tests/test_kanafall.py

clean:
	rm -f kanafall

.PHONY: install uninstall check clean
