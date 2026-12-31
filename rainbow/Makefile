WP = $(shell pkg-config --variable=pkgdatadir wayland-protocols)
WLR = $(shell pkg-config --variable=pkgdatadir wlr-protocols)
XMLS = $(WLR)/unstable/wlr-layer-shell-unstable-v1.xml \
			 $(WP)/stable/viewporter/viewporter.xml \
			 $(WP)/stable/xdg-shell/xdg-shell.xml

rainbow: rainbow.c Makefile
	wayland-scanner client-header $(word 1,$(XMLS)) layer-shell.h
	wayland-scanner client-header $(word 2,$(XMLS)) viewporter.h
	cat /dev/null > protocols.c
	for x in $(XMLS); do wayland-scanner private-code $$x tmp.c && cat tmp.c >> protocols.c; done
	$(CC) -O2 -Wall -o $@ rainbow.c protocols.c -lwayland-client -lm

install: rainbow
	install -Dm755 rainbow $(HOME)/.local/bin/rainbow

clean:
	rm -f rainbow layer-shell.h viewporter.h protocols.c tmp.c

restart: install
	-pkill -x rainbow
	niri msg action spawn -- $(HOME)/.local/bin/rainbow
