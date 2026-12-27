CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -std=c11

all: render_demos splash_test

render_demos: src/render_demos.c src/acxel_engine.c src/acxel_engine.h
	$(CC) $(CFLAGS) -o $@ src/render_demos.c src/acxel_engine.c -lm

splash_test: src/splash_test.c src/boot_splash.c src/acxel_engine.c src/boot_splash.h src/acxel_engine.h
	$(CC) $(CFLAGS) -o $@ src/splash_test.c src/boot_splash.c src/acxel_engine.c -lm

demos: render_demos splash_test
	./render_demos demos
	./splash_test demos

clean:
	rm -f render_demos splash_test
