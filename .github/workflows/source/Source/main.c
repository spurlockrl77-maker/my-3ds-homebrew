/* source/main.c
 * Echoes of the Treaty — first 3DS homebrew prototype
 * Top screen  = story / events
 * Bottom screen = stats + choices
 * Controls: D-Pad, A (confirm), B (back), Start (quit)
 *
 * Build with standard devkitARM + libctru Makefile.
 */

#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ------------------------------------------------------------------ */
/*  Simple game state                                                   */
/* ------------------------------------------------------------------ */

typedef enum {
    SCREEN_TITLE,
    SCREEN_CREATE,
    SCREEN_LIFE,
    SCREEN_EVENT,
    SCREEN_DEAD
} Screen;

typedef struct {
    char name[24];
    int  species;          /* 0 Human, 1 Twi'lek, 2 Zabrak, 3 Chiss */
    int  force_sensitive;  /* 0 no, 1 yes */
    int  age;
    int  day;              /* in-game day (simple counter) */
    int  hp, hp_max;
    int  mood;             /* 0-100 */
    int  stress;           /* 0-100 */
    int  align;            /* -100 dark … +100 light */
    int  fame;
    int  credits;
    int  force_attain;     /* only used if force_sensitive */
    int  alive;
} Player;

typedef struct {
    const char *title;
    const char *text;
    const char *opt1;
    const char *opt2;
    const char *opt3;      /* may be NULL */
    int  effect1_hp, effect1_mood, effect1_stress, effect1_align, effect1_credits, effect1_force;
    int  effect2_hp, effect2_mood, effect2_stress, effect2_align, effect2_credits, effect2_force;
    int  effect3_hp, effect3_mood, effect3_stress, effect3_align, effect3_credits, effect3_force;
} Event;

/* ------------------------------------------------------------------ */
/*  Data                                                                */
/* ------------------------------------------------------------------ */

static const char *species_names[] = {
    "Human", "Twi'lek", "Zabrak", "Chiss"
};

static Event events[] = {
    {
        "A quiet offer",
        "A cloaked figure approaches in the lower levels.\n"
        "\"I have work for someone who doesn't ask questions.\"",
        "Accept the job",
        "Refuse politely",
        "Report them",
        /* opt1 */  0, -5, +10, -8, +350, 0,
        /* opt2 */  0, +5,  -5,  +2,   0, 0,
        /* opt3 */  0,  0, +15, +10,   0, 0
    },
    {
        "Meditation chamber",
        "You find an abandoned meditation chamber.\n"
        "The Force feels unusually strong here.",
        "Meditate deeply",
        "Leave it alone",
        "Search for valuables",
        /* opt1 */  0, +8, -12, +5,  0, +4,
        /* opt2 */  0,  0,   0,  0,  0,  0,
        /* opt3 */  0, -3,  +5, -4, +80, 0
    },
    {
        "Street fight",
        "A brawl spills into the alley. Someone shoves you.",
        "Fight back",
        "Talk them down",
        "Run",
        /* opt1 */ -12, +5, +8, -5,  0, 0,
        /* opt2 */   0, +3, -4, +6,  0, 0,
        /* opt3 */  -2, -8, +6,  0,  0, 0
    },
    {
        "HoloNet news",
        "A HoloNet bulletin reports rising tensions\n"
        "between Republic and Imperial border forces.",
        "Follow the news closely",
        "Ignore it",
        NULL,
        /* opt1 */  0,  0, +5,  0,  0, 0,
        /* opt2 */  0, +2, -3,  0,  0, 0,
        /* opt3 */  0,  0,  0,  0,  0, 0
    },
    {
        "Old contact",
        "A former acquaintance asks for a small loan\n"
        "\"just until the next shipment.\"",
        "Lend 150 credits",
        "Refuse",
        "Ask for something in return",
        /* opt1 */  0, +4,  0, +3, -150, 0,
        /* opt2 */  0, -6, +4, -2,    0, 0,
        /* opt3 */  0,  0, +3,  0,  -50, 0
    }
};
#define EVENT_COUNT (sizeof(events)/sizeof(events[0]))

/* ------------------------------------------------------------------ */
/*  Globals                                                             */
/* ------------------------------------------------------------------ */

static Player player;
static Screen screen = SCREEN_TITLE;
static int cursor = 0;
static int create_step = 0;   /* 0 name, 1 species, 2 force */
static char name_buf[24];
static int name_len = 0;
static int current_event = -1;
static int event_choice_count = 0;

/* ------------------------------------------------------------------ */
/*  Helpers                                                             */
/* ------------------------------------------------------------------ */

static void clamp_stats(void)
{
    if (player.hp > player.hp_max) player.hp = player.hp_max;
    if (player.hp < 0) player.hp = 0;
    if (player.mood > 100) player.mood = 100;
    if (player.mood < 0) player.mood = 0;
    if (player.stress > 100) player.stress = 100;
    if (player.stress < 0) player.stress = 0;
    if (player.align > 100) player.align = 100;
    if (player.align < -100) player.align = -100;
    if (player.force_attain < 0) player.force_attain = 0;
    if (player.credits < 0) player.credits = 0;
}

static void apply_effects(int hp, int mood, int stress, int align, int credits, int force)
{
    player.hp      += hp;
    player.mood    += mood;
    player.stress  += stress;
    player.align   += align;
    player.credits += credits;
    if (player.force_sensitive)
        player.force_attain += force;
    clamp_stats();
    if (player.hp <= 0) {
        player.alive = 0;
        screen = SCREEN_DEAD;
    }
}

static void start_random_event(void)
{
    current_event = rand() % EVENT_COUNT;
    Event *e = &events[current_event];
    event_choice_count = e->opt3 ? 3 : 2;
    cursor = 0;
    screen = SCREEN_EVENT;
}

static void wait_days(int days)
{
    player.day += days;
    player.age = 18 + (player.day / 368);   /* rough year */

    /* passive recovery / drift */
    player.stress -= days / 3;
    if (player.stress < 0) player.stress = 0;
    player.mood += days / 5;
    if (player.mood > 100) player.mood = 100;

    /* chance of event after waiting */
    if (days >= 5 && (rand() % 100) < 40 + days / 2)
        start_random_event();
    else if (days >= 1 && (rand() % 100) < 18)
        start_random_event();
}

/* ------------------------------------------------------------------ */
/*  Drawing                                                             */
/* ------------------------------------------------------------------ */

static void clear_screens(void)
{
    consoleClear();
}

static void draw_title(void)
{
    /* Top */
    consoleSelect(gfxGetPrintConsole(GFX_TOP));
    clear_screens();
    printf("\n\n");
    printf("        ECHOES OF THE TREATY\n");
    printf("   ----------------------------------------\n");
    printf("   A Star Wars Legends life simulator\n");
    printf("   Old Republic era  ·  150 years after\n");
    printf("   the Treaty of Coruscant\n\n");
    printf("   3DS homebrew prototype  ·  v0.1\n\n");
    printf("   Press A to begin\n");
    printf("   Start to quit\n");

    /* Bottom */
    consoleSelect(gfxGetPrintConsole(GFX_BOTTOM));
    clear_screens();
    printf("\n\n");
    printf("  Controls\n");
    printf("  --------\n");
    printf("  D-Pad  : move selection\n");
    printf("  A      : confirm\n");
    printf("  B      : back / cancel\n");
    printf("  Start  : quit\n");
}

static void draw_create(void)
{
    consoleSelect(gfxGetPrintConsole(GFX_TOP));
    clear_screens();
    printf("\n  CHARACTER CREATION\n");
    printf("  --------------------\n\n");

    if (create_step == 0) {
        printf("  Enter your name:\n\n");
        printf("  > %s_\n\n", name_buf);
        printf("  (A = add letter, B = backspace)\n");
        printf("  (X = confirm name)\n");
    } else if (create_step == 1) {
        printf("  Choose species:\n\n");
        for (int i = 0; i < 4; i++)
            printf("  %c %s\n", (cursor == i) ? '>' : ' ', species_names[i]);
    } else if (create_step == 2) {
        printf("  Force sensitivity?\n\n");
        printf("  %c Not sensitive\n", (cursor == 0) ? '>' : ' ');
        printf("  %c Force-sensitive\n", (cursor == 1) ? '>' : ' ');
    }

    consoleSelect(gfxGetPrintConsole(GFX_BOTTOM));
    clear_screens();
    printf("\n  Creation progress\n");
    printf("  -----------------\n");
    printf("  Name     : %s\n", name_len ? name_buf : "(none)");
    printf("  Species  : %s\n", create_step > 1 ? species_names[player.species] : "-");
    printf("  Force    : %s\n", create_step > 2 ? (player.force_sensitive ? "Yes" : "No") : "-");
}

static void draw_life(void)
{
    consoleSelect(gfxGetPrintConsole(GFX_TOP));
    clear_screens();
    printf("\n  %s  ·  Day %d\n", player.name, player.day);
    printf("  ----------------------------------------\n\n");
    printf("  You stand in a quiet district of a\n");
    printf("  mid-rim world. The Long Cold Peace\n");
    printf("  still holds, but the galaxy feels\n");
    printf("  restless.\n\n");
    printf("  What will you do?\n");

    consoleSelect(gfxGetPrintConsole(GFX_BOTTOM));
    clear_screens();
    printf("  STATS\n");
    printf("  --------------------\n");
    printf("  Age      %d\n", player.age);
    printf("  Species  %s\n", species_names[player.species]);
    printf("  HP       %d / %d\n", player.hp, player.hp_max);
    printf("  Mood     %d\n", player.mood);
    printf("  Stress   %d\n", player.stress);
    printf("  Align    %d\n", player.align);
    printf("  Credits  %d\n", player.credits);
    if (player.force_sensitive)
        printf("  Force    %d\n", player.force_attain);
    printf("\n  ACTIONS\n");
    printf("  --------------------\n");
    printf("  %c Wait 1 day\n",   cursor == 0 ? '>' : ' ');
    printf("  %c Wait 1 week\n",  cursor == 1 ? '>' : ' ');
    printf("  %c Wait 1 month\n", cursor == 2 ? '>' : ' ');
    printf("  %c Rest (recover)\n", cursor == 3 ? '>' : ' ');
    printf("  %c Seek opportunity\n", cursor == 4 ? '>' : ' ');
}

static void draw_event(void)
{
    Event *e = &events[current_event];

    consoleSelect(gfxGetPrintConsole(GFX_TOP));
    clear_screens();
    printf("\n  EVENT: %s\n", e->title);
    printf("  ----------------------------------------\n\n");
    printf("%s\n", e->text);

    consoleSelect(gfxGetPrintConsole(GFX_BOTTOM));
    clear_screens();
    printf("  Choose a response\n");
    printf("  --------------------\n");
    printf("  %c %s\n", cursor == 0 ? '>' : ' ', e->opt1);
    printf("  %c %s\n", cursor == 1 ? '>' : ' ', e->opt2);
    if (e->opt3)
        printf("  %c %s\n", cursor == 2 ? '>' : ' ', e->opt3);
}

static void draw_dead(void)
{
    consoleSelect(gfxGetPrintConsole(GFX_TOP));
    clear_screens();
    printf("\n\n");
    printf("        YOUR STORY ENDS\n");
    printf("   ----------------------------------------\n\n");
    printf("   %s died on day %d.\n\n", player.name, player.day);
    printf("   Age %d  ·  Align %d  ·  Fame %d\n\n", player.age, player.align, player.fame);
    printf("   Press A to return to title.\n");

    consoleSelect(gfxGetPrintConsole(GFX_BOTTOM));
    clear_screens();
}

static void draw(void)
{
    switch (screen) {
    case SCREEN_TITLE:  draw_title();  break;
    case SCREEN_CREATE: draw_create(); break;
    case SCREEN_LIFE:   draw_life();   break;
    case SCREEN_EVENT:  draw_event();  break;
    case SCREEN_DEAD:   draw_dead();   break;
    }
}

/* ------------------------------------------------------------------ */
/*  Input handling                                                      */
/* ------------------------------------------------------------------ */

static void handle_title(u32 kDown)
{
    if (kDown & KEY_A) {
        /* reset creation */
        memset(&player, 0, sizeof(player));
        memset(name_buf, 0, sizeof(name_buf));
        name_len = 0;
        create_step = 0;
        cursor = 0;
        player.hp = player.hp_max = 100;
        player.mood = 70;
        player.stress = 20;
        player.align = 0;
        player.credits = 200;
        player.age = 18;
        player.alive = 1;
        screen = SCREEN_CREATE;
    }
}

static void handle_create(u32 kDown)
{
    if (create_step == 0) {
        /* very simple name entry: cycle letters with D-Pad, A adds, B deletes */
        static char letter = 'A';
        if (kDown & KEY_UP) {
            letter++;
            if (letter > 'Z') letter = 'A';
        }
        if (kDown & KEY_DOWN) {
            letter--;
            if (letter < 'A') letter = 'Z';
        }
        if (kDown & KEY_A && name_len < 20) {
            name_buf[name_len++] = letter;
            name_buf[name_len] = '\0';
        }
        if (kDown & KEY_B && name_len > 0) {
            name_buf[--name_len] = '\0';
        }
        if (kDown & KEY_X && name_len > 0) {
            strncpy(player.name, name_buf, sizeof(player.name) - 1);
            create_step = 1;
            cursor = 0;
        }
    } else if (create_step == 1) {
        if (kDown & KEY_UP)   cursor = (cursor + 3) % 4;
        if (kDown & KEY_DOWN) cursor = (cursor + 1) % 4;
        if (kDown & KEY_A) {
            player.species = cursor;
            create_step = 2;
            cursor = 0;
        }
        if (kDown & KEY_B) {
            create_step = 0;
        }
    } else if (create_step == 2) {
        if (kDown & KEY_UP || kDown & KEY_DOWN) cursor ^= 1;
        if (kDown & KEY_A) {
            player.force_sensitive = cursor;
            if (player.force_sensitive) player.force_attain = 1;
            screen = SCREEN_LIFE;
            cursor = 0;
        }
        if (kDown & KEY_B) {
            create_step = 1;
            cursor = player.species;
        }
    }
}

static void handle_life(u32 kDown)
{
    if (kDown & KEY_UP)   cursor = (cursor + 4) % 5;
    if (kDown & KEY_DOWN) cursor = (cursor + 1) % 5;

    if (kDown & KEY_A) {
        switch (cursor) {
        case 0: wait_days(1);  break;
        case 1: wait_days(5);  break;
        case 2: wait_days(35); break;
        case 3: /* rest */
            player.hp += 8;
            player.stress -= 15;
            player.mood += 6;
            clamp_stats();
            player.day += 1;
            break;
        case 4: /* seek opportunity */
            start_random_event();
            break;
        }
    }
}

static void handle_event(u32 kDown)
{
    if (kDown & KEY_UP)   cursor = (cursor + event_choice_count - 1) % event_choice_count;
    if (kDown & KEY_DOWN) cursor = (cursor + 1) % event_choice_count;

    if (kDown & KEY_A) {
        Event *e = &events[current_event];
        if (cursor == 0)
            apply_effects(e->effect1_hp, e->effect1_mood, e->effect1_stress,
                          e->effect1_align, e->effect1_credits, e->effect1_force);
        else if (cursor == 1)
            apply_effects(e->effect2_hp, e->effect2_mood, e->effect2_stress,
                          e->effect2_align, e->effect2_credits, e->effect2_force);
        else if (cursor == 2 && e->opt3)
            apply_effects(e->effect3_hp, e->effect3_mood, e->effect3_stress,
                          e->effect3_align, e->effect3_credits, e->effect3_force);

        if (player.alive)
            screen = SCREEN_LIFE;
        cursor = 0;
        current_event = -1;
    }
}

static void handle_dead(u32 kDown)
{
    if (kDown & KEY_A) {
        screen = SCREEN_TITLE;
        cursor = 0;
    }
}

/* ------------------------------------------------------------------ */
/*  Main                                                                */
/* ------------------------------------------------------------------ */

int main(int argc, char **argv)
{
    gfxInitDefault();
    consoleInit(GFX_TOP, NULL);
    consoleInit(GFX_BOTTOM, NULL);

    srand(time(NULL) ^ osGetTime());

    screen = SCREEN_TITLE;
    draw();

    while (aptMainLoop()) {
        hidScanInput();
        u32 kDown = hidKeysDown();

        if (kDown & KEY_START)
            break;

        switch (screen) {
        case SCREEN_TITLE:  handle_title(kDown);  break;
        case SCREEN_CREATE: handle_create(kDown); break;
        case SCREEN_LIFE:   handle_life(kDown);   break;
        case SCREEN_EVENT:  handle_event(kDown);  break;
        case SCREEN_DEAD:   handle_dead(kDown);   break;
        }

        draw();
        gfxFlushBuffers();
        gfxSwapBuffers();
        gspWaitForVBlank();
    }

    gfxExit();
    return 0;
}
