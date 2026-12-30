/* Entrada comun (teclado y control) para el juego y los menus, SDL2 */
#ifndef PORT_INPUT_H
#define PORT_INPUT_H
#include <SDL2/SDL.h>

/* Los botones del control se representan como codigos que ninguna tecla usa */
#define PAD_BASE      0x20000000
#define PAD_BTN(b)    (PAD_BASE + (int)(b))      /* boton de SDL_GameController */
#define PAD_L2        (PAD_BASE + 0x100)         /* gatillos */
#define PAD_R2        (PAD_BASE + 0x101)
#define PAD_LS_UP     (PAD_BASE + 0x110)         /* stick izquierdo */
#define PAD_LS_DOWN   (PAD_BASE + 0x111)
#define PAD_LS_LEFT   (PAD_BASE + 0x112)
#define PAD_LS_RIGHT  (PAD_BASE + 0x113)
#define PAD_JOY(b)    (PAD_BASE + 0x200 + (int)(b))  /* joystick sin perfil de control */
#define PAD_TOUCH(b)  (PAD_BASE + 0x300 + (int)(b))  /* botones tactiles: bit de PlayStation */
#define IS_JOY(c)     ((c) >= PAD_JOY(0) && (c) < PAD_JOY(64))
#define IS_TOUCH(c)   ((c) >= PAD_TOUCH(0) && (c) < PAD_TOUCH(16))
#define IS_PAD(c)     ((c) >= PAD_BASE && (c) < PAD_BASE + 0x1000)

#define IN_NONE     0     /* no hay mas eventos */
#define IN_KEY      1     /* se presiono o solto algo */
#define IN_QUIT    -1
#define IN_UNPLUG  -2     /* se desconecto el control */

int port_event(int *code, int *down);

/* pantalla */
SDL_Surface *port_menu_surface(void);
void port_present(SDL_Surface *surf);
#endif
