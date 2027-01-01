/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Lizardman, Assassin and Berserker at the end of Arcade: their own motions and voices there.

   The three have no story on the disc, and the Xbox's Arcade never lets them in, so nothing of its last two fights was
   made for them. Every fighter's moves are a list of states with small scripts, run by 0x9A0B0: a script asks (0xDACA0:
   the question's number, then its arguments) and goes to a state (0x3ED00). State 0x1000 picks what a fighter does
   before and after a fight. The three have their own intros and win poses there, but three more states are left over
   from the character each was made from (Cassandra, Yunsung, Astaroth):

                       after the destined battle    before Inferno    after Inferno
     Lizardman (30)            0x100D                  0x100C            0x100F
     Assassin  (31)            0x100D                  0x100C            0x100E
     Berserker (32)            0x100E                  0x100D            0x100F

   - The seventh fight is a "destined battle" (0x52E70), with a scene before it. The scene's pack is named by the
     character; theirs is none, and they got the guest slot's (Spawn's, boss_form in sc2_hooks.c). For them the fight is
     an ordinary one, with an ordinary intro and one of their win poses.
     The one who beats them there asks the same question before the win pose, and would speak from the bank of the scene's
     voices, which isn't the one loaded after an ordinary fight (Talim, their rival, was silent): told no too.
   - Before Inferno their script, told that the opponent is someone else, picks one of their intros.
   - After Inferno (step 15, 0x37A00) they take the win pose below. From the step's frame 324 on the winner is shown
     again, in a state of its own that the pose does not lead to: it is started there. That state's script already
     names the three among those who take no sword, as the camera for them does (final_scene, sc2_hooks.c).
   - The voices of those scenes are a bank of their own (2, 0xEFF70), which is silent for them. They get the bank of
     their win poses' (1) instead, and as Inferno appears (step 12, 0x3B950), where the others speak, Assassin and
     Berserker are heard with a line of it. Lizardman's is silent too: he roars, as he does when he wins. */
#include "sc2_hooks.h"
#include "sc2_fighter.h"
#include "kernel_abi.h"

extern void sub_00037A00(void);
extern void sub_0003B950(void);
extern void sub_0003C850(void);
extern void sub_0003ED00(void);
extern void sub_00052E70(void);
extern void sub_000DACA0(void);
extern void sub_000EFF70(void);

enum {
    MODE = 0x0039895Eu,          /* s16: 1 is Arcade */
    FIGHT = 0x00398960u,         /* s16: the fight's number */
    STEP = 0x00398968u,          /* the fight's step */
    STEP_FRAME = 0x0039896Cu,
    PLAYER = 0x00398A08u,        /* the fighter's record: the last fight's winner, the player */
    REVEAL_STATE = 0x00398C98u, REVEAL_FRAME = 0x00398C9Cu,   /* the scene Inferno appears in: 2 as it plays */
    BEFORE_INFERNO = 7, AFTER_INFERNO = 15, REVEAL = 12,
    INFERNO = 19, DESTINED = 7,
    ASK_OPPONENT = 0x3C, ASK_FIGHT = 0x58,
    SHOWN_AGAIN_FRAME = 324, REVEAL_LINE_FRAME = 720,
    WIN_VOICES = 1, SCENE_VOICES = 2,
    WIN_VOICE = 0x200C, BATTLE_VOICE = 0x1006,   /* a line's kind (0xEF8F0): of the win poses' bank, of those always there */
};

typedef struct {
    uint16_t after_inferno;   /* the state left over */
    uint16_t win;             /* the win pose in its place */
    uint16_t shown_again;     /* the state of the scene's second half */
    uint16_t voice, line;     /* what is heard as Inferno appears */
} BonusFighter;

static const BonusFighter *bonus(int character)
{
    static const BonusFighter fighters[3] = {
        {0x100Fu, 0x100Au, 0x1020u, BATTLE_VOICE, 2u},   /* Lizardman */
        {0x100Eu, 0x1008u, 0x101Fu, WIN_VOICE, 1u},   /* Assassin */
        {0x100Fu, 0x1005u, 0x1020u, WIN_VOICE, 1u},   /* Berserker */
    };
    return character >= 30 && character <= 32 ? &fighters[character - 30] : NULL;
}

static int character_of(uint32_t fighter)
{
    return fighter ? *(const int16_t *)(const void *)recomp_memory(fighter + 0x58u, 2u) : -1;
}

/* A step's frame in this release: the European program counts a step's frames at its own picture rate (50 a second or
   60), by the factor all its steps' times are divided by */
static uint32_t step_frame(uint32_t frame)
{
#if SC2_PAL
    const float rate = *(const float *)(const void *)recomp_memory(0x00385B90u, 4u);
    return rate > 0.0f ? (uint32_t)(1.0f / rate * (float)frame) : frame;
#else
    return frame;
#endif
}

static int is_bonus(uint32_t fighter) { return bonus(character_of(fighter)) != NULL; }

/* 0x52E70(): whether the fight is a destined battle */
static void destined_battle(void)
{
    sub_00052E70();
    if (recomp_runtime.registers.eax && is_bonus(*recomp_memory_u32(PLAYER))) recomp_runtime.registers.eax = 0u;
}

/* 0x3C850(): the step before a fight's intro, a frame of it. It asks for the fight's number itself, and goes on to the
   destined battle's scene in the intro's place */
static void before_fight(void)
{
    int16_t *fight = (int16_t *)(void *)recomp_memory(FIGHT, 2u);
    const int ordinary = *fight == DESTINED && *(const int16_t *)(const void *)recomp_memory(MODE, 2u) == 1
        && is_bonus(*recomp_memory_u32(PLAYER));
    if (ordinary) *fight = DESTINED - 1;
    sub_0003C850();
    if (ordinary) *fight = DESTINED;
}

/* 0xDACA0(fighter, count, arguments): a script's question */
static void script_question(void)
{
    const uint32_t esp = recomp_runtime.registers.esp;
    const uint32_t fighter = *recomp_memory_u32(esp + 4u);
    const int16_t *asked = (const int16_t *)(const void *)recomp_memory(*recomp_memory_u32(esp + 12u), 4u);
    const int asks = is_bonus(fighter);
    const int beats_one = !asks && *(const int16_t *)(const void *)recomp_memory(MODE, 2u) == 1
        && is_bonus(*recomp_memory_u32(PLAYER));
    if (((asks || beats_one) && asked[0] == ASK_FIGHT && asked[1] == DESTINED)
        || (asks && asked[0] == ASK_OPPONENT && asked[1] == INFERNO && *recomp_memory_u32(STEP) == BEFORE_INFERNO)) {
        recomp_runtime.registers.eax = 0u;
        recomp_runtime.registers.esp += 4u;   /* the original's ret */
        return;
    }
    sub_000DACA0();
}

/* 0x3ED00(fighter, count, arguments): a script goes to another state */
static void script_goes_to(void)
{
    const uint32_t esp = recomp_runtime.registers.esp;
    const BonusFighter *b = bonus(character_of(*recomp_memory_u32(esp + 4u)));
    if (b && *recomp_memory_u32(STEP) == AFTER_INFERNO) {
        uint16_t *state = (uint16_t *)(void *)recomp_memory(*recomp_memory_u32(esp + 12u), 2u);
        if (*state == b->after_inferno) *state = b->win;
    }
    sub_0003ED00();
}

/* 0x37A00(): the step after Inferno, a frame of it */
static void after_inferno(void)
{
    const uint32_t frame = *recomp_memory_u32(STEP_FRAME);
    sub_00037A00();
    const uint32_t fighter = *recomp_memory_u32(PLAYER);
    const BonusFighter *b = bonus(character_of(fighter));
    if (!b || frame != step_frame(SHOWN_AGAIN_FRAME)) return;
    /* (as 0x4A9F0 starts state 0x1000) */
    const uint32_t start[8] = {fighter, 0u, b->shown_again, 0u, 0xFFFFFFFFu, 0xFFFFFFFFu, 0u, 1u};
    const RecompRegisters saved = recomp_runtime.registers;
    kernel_call_guest(0x0003FCF0u, start, 8u);
    recomp_runtime.registers = saved;
}

/* 0xEFF70(fighter, bank, place): loads a bank of the fighter's voices */
static void voices_load(void)
{
    const uint32_t esp = recomp_runtime.registers.esp;
    uint32_t *bank = recomp_memory_u32(esp + 8u);
    if (*bank == SCENE_VOICES && is_bonus(*recomp_memory_u32(esp + 4u))) *bank = WIN_VOICES;
    sub_000EFF70();
}

/* 0x3B950(): the scene Inferno appears in, a frame of it */
static void inferno_appears(void)
{
    const uint32_t state = *recomp_memory_u32(REVEAL_STATE), frame = *recomp_memory_u32(REVEAL_FRAME);
    sub_0003B950();
    const uint32_t fighter = *recomp_memory_u32(PLAYER);
    const BonusFighter *b = bonus(character_of(fighter));
    if (!b || state != 2u || frame != step_frame(REVEAL_LINE_FRAME)) return;
    const uint32_t line[4] = {fighter, b->voice, b->line, 0u};
    const RecompRegisters saved = recomp_runtime.registers;
    kernel_call_guest(0x000EF8F0u, line, 4u);
    recomp_runtime.registers = saved;
}

RecompFunction sc2_bonus_fighters_lookup(uint32_t address)
{
    switch (address) {
    case 0x00037A00u: return after_inferno;
    case 0x0003B950u: return inferno_appears;
    case 0x0003C850u: return before_fight;
    case 0x0003ED00u: return script_goes_to;
    case 0x00052E70u: return destined_battle;
    case 0x000DACA0u: return script_question;
    case 0x000EFF70u: return voices_load;
    default: return NULL;
    }
}
