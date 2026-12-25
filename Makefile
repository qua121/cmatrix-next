CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra
PREFIX ?= /usr/local
MANDIR ?= $(PREFIX)/share/man

cmatrix: cmatrix.c
	$(CC) -std=c99 $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ cmatrix.c

install: cmatrix
	install -d "$(DESTDIR)$(PREFIX)/bin" "$(DESTDIR)$(MANDIR)/man1"
	install -m 755 cmatrix "$(DESTDIR)$(PREFIX)/bin/cmatrix"
	install -m 644 cmatrix.1 "$(DESTDIR)$(MANDIR)/man1/cmatrix.1"

uninstall:
	rm -f "$(DESTDIR)$(PREFIX)/bin/cmatrix" "$(DESTDIR)$(MANDIR)/man1/cmatrix.1"

check: cmatrix
	python3 tests/test_cmatrix.py

clean:
	rm -f cmatrix

.PHONY: install uninstall check clean
