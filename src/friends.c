/* SPDX-License-Identifier: MIT */
/* BeepBoop: who's who. The friends (their register, their kit, how they look) and the drum kits.
 * The friends' voices are in synth.c (PATCH), their recordings in samples.c (docs/SAMPLES.md). */
#include "bb.h"
#include "samples.h"

#define NO_KIT 0xFFu
#define C(r, g, b) RGB(r, g, b)

const friend_t FRIEND[FR_COUNT] = {
    /*                kit     oct  body              belly             accent            shape     ears          nose       extras */
    [FR_KITTY] = {NO_KIT, 0, C(255, 170, 90), C(255, 225, 190), 0, SH_ROUND, EA_POINTY, NO_DOT, 0},
    [FR_PENGUIN] = {NO_KIT, 0, C(40, 45, 70), C(250, 250, 255), 0, SH_ROUND, EA_NONE, NO_BEAK, 0},
    [FR_FOX] = {NO_KIT, 0, C(240, 130, 50), C(255, 245, 235), C(60, 40, 40), SH_ROUND, EA_POINTY, NO_POINT, 0},
    [FR_OWL] = {NO_KIT, 0, C(150, 110, 80), C(235, 215, 180), C(255, 170, 40), SH_TALL, EA_TUFTS, NO_BEAK, EX_BIGEYES | EX_WINGS},
    [FR_FROG] = {NO_KIT, 0, C(90, 200, 80), C(190, 240, 150), 0, SH_WIDE, EA_NONE, NO_DOT, 0},
    [FR_TURTLE] = {NO_KIT, 0, C(160, 215, 110), C(220, 240, 170), C(70, 140, 80), SH_ROUND, EA_NONE, NO_DOT, EX_SHELL},
    [FR_MOUSE] = {NO_KIT, 1, C(185, 185, 200), C(240, 235, 240), C(255, 150, 180), SH_ROUND, EA_BIG, NO_DOT, EX_WHISKERS},
    [FR_SEAL] = {NO_KIT, 0, C(130, 145, 170), C(200, 210, 225), C(40, 40, 50), SH_WIDE, EA_NONE, NO_DOT, EX_WHISKERS},
    [FR_HEDGEHOG] = {NO_KIT, 0, C(235, 195, 145), C(250, 230, 200), C(120, 80, 50), SH_ROUND, EA_SMALL, NO_POINT, EX_SPIKES},
    [FR_DEER] = {NO_KIT, 0, C(190, 120, 70), C(245, 225, 195), C(140, 90, 50), SH_ROUND, EA_ANTLERS, NO_MUZZLE, EX_SPOTS},
    [FR_JELLYFISH] = {NO_KIT, 0, C(255, 150, 210), C(255, 200, 235), C(200, 120, 255), SH_DOME, EA_NONE, NO_NONE, EX_TENTACLES},
    [FR_UNICORN] = {NO_KIT, 0, C(255, 245, 255), C(255, 230, 245), C(255, 200, 60), SH_ROUND, EA_POINTY, NO_MUZZLE, EX_HORN | EX_MANE | EX_RAINBOW},
    [FR_BUNNY] = {NO_KIT, 0, C(250, 235, 245), C(255, 160, 200), 0, SH_ROUND, EA_NONE, NO_DOT, 0},
    [FR_GIRAFFE] = {NO_KIT, 0, C(250, 205, 90), C(255, 235, 180), C(190, 110, 50), SH_TALL, EA_OSSICONES, NO_MUZZLE, EX_SPOTS},
    [FR_BEE] = {NO_KIT, 0, C(255, 205, 40), 0, 0, SH_ROUND, EA_NONE, NO_DOT, 0},
    [FR_SPIDER] = {NO_KIT, 0, C(110, 70, 150), C(150, 110, 190), C(60, 40, 90), SH_ROUND, EA_NONE, NO_NONE, EX_LEGS | EX_BIGEYES},
    [FR_HORSE] = {NO_KIT, 0, C(170, 110, 70), C(225, 185, 150), C(90, 55, 35), SH_TALL, EA_POINTY, NO_MUZZLE, EX_MANE},
    [FR_BIRD] = {NO_KIT, 1, C(80, 170, 255), C(200, 235, 255), 0, SH_ROUND, EA_NONE, NO_BEAK, 0},
    [FR_DUCK] = {NO_KIT, 0, C(250, 250, 250), C(255, 255, 255), C(255, 160, 40), SH_ROUND, EA_NONE, NO_BILL, EX_CREST},
    [FR_CHICK] = {NO_KIT, 1, C(255, 220, 60), C(255, 240, 150), C(255, 150, 40), SH_ROUND, EA_NONE, NO_BEAK, EX_CREST | EX_WINGS},
    [FR_PIG] = {NO_KIT, 0, C(255, 170, 190), C(255, 200, 215), C(230, 110, 140), SH_ROUND, EA_POINTY, NO_SNOUT, 0},
    [FR_COOLCAT] = {NO_KIT, 0, C(120, 120, 220), C(190, 190, 250), C(30, 30, 40), SH_ROUND, EA_POINTY, NO_DOT, EX_SHADES | EX_WHISKERS},
    [FR_LION] = {NO_KIT, 0, C(250, 190, 70), C(255, 230, 170), 0, SH_ROUND, EA_NONE, NO_DOT, 0},
    [FR_BEAR] = {NO_KIT, -1, C(165, 105, 60), C(225, 180, 130), 0, SH_ROUND, EA_ROUND, NO_DOT, 0},
    [FR_ELEPHANT] = {NO_KIT, 0, C(150, 160, 195), C(220, 170, 190), 0, SH_ROUND, EA_NONE, NO_NONE, 0},
    [FR_SHEEP] = {NO_KIT, 0, C(70, 60, 70), C(110, 100, 110), C(250, 250, 250), SH_ROUND, EA_FLOPPY, NO_NONE, EX_WOOL},
    [FR_COW] = {NO_KIT, -1, C(250, 250, 250), C(255, 190, 200), C(40, 40, 45), SH_WIDE, EA_HORNS, NO_MUZZLE, EX_SPOTS},
    [FR_ROBOT] = {NO_KIT, 0, C(175, 185, 205), 0, 0, SH_ROUND, EA_NONE, NO_NONE, 0},
    [FR_GHOST] = {NO_KIT, 0, C(235, 235, 255), 0, 0, SH_ROUND, EA_NONE, NO_NONE, 0},
    [FR_WHALE] = {NO_KIT, -1, C(70, 120, 210), C(190, 215, 250), 0, SH_WIDE, EA_NONE, NO_NONE, 0},
    [FR_DINO] = {NO_KIT, -1, C(110, 200, 120), C(200, 240, 170), 0, SH_ROUND, EA_NONE, NO_DOT, 0},
    [FR_DRAGON] = {NO_KIT, 0, C(230, 70, 60), C(255, 210, 90), C(255, 150, 40), SH_ROUND, EA_HORNS, NO_SNOUT, EX_WINGS | EX_SPIKES},
    [FR_OCTOPUS] = {KIT_WORLD, 0, C(250, 120, 80), C(255, 170, 140), C(220, 80, 60), SH_TALL, EA_NONE, NO_NONE, EX_TENTACLES},
    [FR_HIPPO] = {KIT_ORCHESTRA, 0, C(170, 150, 205), C(220, 200, 240), C(120, 100, 150), SH_WIDE, EA_SMALL, NO_MUZZLE, 0},
    [FR_DOG] = {KIT_808, 0, C(220, 175, 115), C(250, 235, 210), C(120, 80, 50), SH_ROUND, EA_FLOPPY, NO_MUZZLE, EX_PHONES},
    [FR_HAMSTER] = {KIT_CHIP, 0, C(240, 175, 100), C(255, 235, 210), C(255, 150, 160), SH_ROUND, EA_SMALL, NO_DOT, EX_CHEEKS},
    [FR_RACCOON] = {KIT_KITCHEN, 0, C(150, 150, 165), C(225, 225, 230), C(40, 40, 50), SH_ROUND, EA_POINTY, NO_DOT, EX_MASK},
    [FR_ALIEN] = {KIT_SPACE, 0, C(120, 230, 120), C(180, 250, 180), C(20, 20, 30), SH_TALL, EA_NONE, NO_NONE, EX_ANTENNAE | EX_BIGEYES},
    [FR_MONKEY] = {KIT_ACOUSTIC, 0, C(140, 90, 50), C(235, 200, 160), 0, SH_ROUND, EA_ROUND, NO_DOT, 0},
};

/* ---- the kits: keys F3 (key 0) .. G5 (key 26); big, low drums on the left. S(): a recording, M(): a model */
#define S(set, semis, cls) {DRUM_SAMPLE | SS_##set, 0, semis, DC_##cls}
#define M(model, param, cls) {DRUM_##model, param, 0, DC_##cls}

const kit_t KIT[KIT_COUNT] = {
    [KIT_ACOUSTIC] = {/* the Monkey: a real drum kit */
                      {S(KICK, -3, KICK), S(KICK, -6, KICK), S(KICK, 0, KICK), S(TOMLO, -4, TOM), S(TOMLO, 0, TOM),
                       S(TOMLO, 3, TOM), S(TOMHI, -2, TOM), S(TOMHI, 0, TOM), M(RIM, 0, SNARE), S(SNARE, 0, SNARE),
                       S(CLAP, -2, SNARE), S(SNARE, 3, SNARE), S(CLAP, 0, SNARE), S(HAT, 2, HAT), S(HAT, 0, HAT),
                       S(HATO, 2, HAT), S(HATO, 0, HAT), S(COWBELL, 0, BELL), S(SHAKER, 0, SHAKE), S(TAMB, 0, SHAKE),
                       S(WOODBLOCK, 0, WOOD), S(CRASH, -3, HAT), S(TRIANGLE, 0, BELL), S(CRASH, 0, HAT),
                       S(FINGERCYM, 0, BELL), S(TRIANGLE, 4, BELL), S(CRASH, 3, HAT)},
                      {S(KICK, 0, KICK), S(SNARE, 0, SNARE), S(HAT, 0, HAT), S(HATO, 0, HAT), S(CLAP, 0, SNARE),
                       M(RIM, 0, SNARE), S(SHAKER, 0, SHAKE), S(WOODBLOCK, 0, WOOD), S(WOODBLOCK, -5, WOOD),
                       S(TOMHI, 0, TOM), S(CRASH, 0, HAT)}},
    [KIT_WORLD] = {/* the Octopus: hands on drums from everywhere */
                   {S(FRAME, -2, KICK), S(CAJON, -3, KICK), S(CAJON, 0, KICK), S(LOGLO, 0, TOM), S(CONGA, -3, TOM),
                    S(LOGHI, 0, TOM), S(CONGA, 0, TOM), S(CONGASLAP, 0, TOM), S(DARBUKA, 0, SNARE),
                    S(CAJONSLAP, 0, SNARE), S(BONGOLO, 0, TOM), S(BONGOHI, 0, TOM), S(CLAVES, 0, WOOD),
                    S(SHAKER, 0, SHAKE), S(GUIRO, 0, SHAKE), S(CABASA, 0, SHAKE), S(TAMB, 0, SHAKE),
                    S(AGOGOLO, 0, BELL), S(AGOGOHI, 0, BELL), S(COWBELL, 0, BELL), S(WOODBLOCK, 0, WOOD),
                    S(WOODBLOCK, 5, WOOD), S(SLEIGH, 0, SHAKE), S(TRIANGLE, 0, BELL), S(VIBRASLAP, 0, FX),
                    S(TRIANGLE, 5, BELL), S(WINDCHIME, 0, BELL)},
                   {S(CAJON, 0, KICK), S(CAJONSLAP, 0, SNARE), S(SHAKER, 0, SHAKE), S(CABASA, 0, SHAKE),
                    S(CLAVES, 0, WOOD), S(CLAVES, 0, WOOD), S(SHAKER, 0, SHAKE), S(WOODBLOCK, 0, WOOD),
                    S(WOODBLOCK, -5, WOOD), S(CONGA, 0, TOM), S(TAMB, 0, SHAKE)}},
    [KIT_ORCHESTRA] = {/* the Hippo: the orchestra's percussion, and its silly drawer */
                       {S(TIMPANI, -5, KICK), S(TIMPANI, -3, KICK), S(TIMPANI, 0, KICK), S(GONG, -3, FX),
                        S(GONG, 0, FX), S(TIMPANI, 4, TOM), S(TIMPANI, 7, TOM), S(SNARE, 0, SNARE),
                        S(SLAPSTICK, 0, WOOD), S(RATCHET, 0, FX), S(ANVIL, 0, BELL), S(FLEXATONE, 0, FX),
                        S(VIBRASLAP, 0, FX), S(TRAIN, 0, FX), S(SIREN, 0, FX), S(OCEAN, 0, SHAKE), S(SLEIGH, 0, SHAKE),
                        S(TUBEBELL, -5, BELL), S(TUBEBELL, 0, BELL), S(BELLTREE, 0, BELL), S(TRIANGLE, 0, BELL),
                        S(WINDCHIME, 0, BELL), S(FINGERCYM, 0, BELL), S(CRASH, 0, HAT), S(TUBEBELL, 7, BELL),
                        S(TRIANGLE, 7, BELL), S(CRASH, -4, HAT)},
                       {S(TIMPANI, 0, KICK), S(SNARE, 0, SNARE), S(SLEIGH, 0, SHAKE), S(TAMB, 0, SHAKE),
                        S(SLAPSTICK, 0, WOOD), S(SLAPSTICK, 0, WOOD), S(SLEIGH, 0, SHAKE), S(WOODBLOCK, 0, WOOD),
                        S(WOODBLOCK, -5, WOOD), S(TIMPANI, 5, TOM), S(CRASH, 0, HAT)}},
    [KIT_808] = {/* the Dog: a drum machine, all synthesised */
                 {M(808KICK, 0, KICK), M(808KICK, 4, KICK), M(808KICK, 8, KICK), M(TOM, 0, TOM), M(TOM, 3, TOM),
                  M(TOM, 6, TOM), M(TOM, 9, TOM), M(TOM, 12, TOM), M(RIM, 0, SNARE), M(808SNARE, 0, SNARE),
                  M(CLAP, 0, SNARE), M(808SNARE, 6, SNARE), M(CLAP, 4, SNARE), M(METALHAT, 2, HAT), M(METALHAT, 0, HAT),
                  M(METALHAT, 8, HAT), M(METALHAT, 12, HAT), M(COWBELL, 0, BELL), M(SHAKER, 0, SHAKE), M(CONGA, 0, TOM),
                  M(CONGA, 6, TOM), M(WOOD, 8, WOOD), M(COWBELL, 8, BELL), M(CRASH, 0, HAT), M(ZAP, 0, FX),
                  M(BELL, 0, BELL), M(CRASH, 0, HAT)},
                 {M(808KICK, 0, KICK), M(808SNARE, 0, SNARE), M(METALHAT, 0, HAT), M(METALHAT, 10, HAT), M(CLAP, 0, SNARE),
                  M(RIM, 0, SNARE), M(SHAKER, 0, SHAKE), M(WOOD, 12, WOOD), M(WOOD, 4, WOOD), M(TOM, 6, TOM),
                  M(CRASH, 0, HAT)}},
    [KIT_CHIP] = {/* the Hamster: video-game drums */
                  {M(CHIPTONE, 0, KICK), M(CHIPTONE, 2, KICK), M(CHIPTONE, 4, KICK), M(CHIPTONE, 6, TOM),
                   M(CHIPTONE, 8, TOM), M(CHIPTONE, 10, TOM), M(CHIPTONE, 12, TOM), M(CHIPTONE, 14, TOM),
                   M(CHIPNOISE, 2, SNARE), M(CHIPNOISE, 4, SNARE), M(CHIPNOISE, 5, SNARE), M(CHIPNOISE, 6, SNARE),
                   M(CHIPNOISE, 7, SNARE), M(CHIPNOISE, 9, HAT), M(CHIPNOISE, 10, HAT), M(CHIPNOISE, 12, HAT),
                   M(CHIPNOISE, 13, HAT), M(POP, 0, FX), M(POP, 4, FX), M(ZAP, 4, FX), M(BOING, 4, FX),
                   M(CHIPTONE, 18, BELL), M(CHIPTONE, 20, BELL), M(CHIPNOISE, 15, HAT), M(ZAP, 8, FX), M(POP, 8, FX),
                   M(CHIPNOISE, 14, HAT)},
                  {M(CHIPTONE, 0, KICK), M(CHIPNOISE, 5, SNARE), M(CHIPNOISE, 10, HAT), M(CHIPNOISE, 13, HAT),
                   M(CHIPNOISE, 6, SNARE), M(CHIPTONE, 16, SNARE), M(CHIPNOISE, 9, HAT), M(CHIPTONE, 18, WOOD),
                   M(CHIPTONE, 14, WOOD), M(CHIPTONE, 8, TOM), M(CHIPNOISE, 15, HAT)}},
    [KIT_KITCHEN] = {/* the Raccoon: pots, pans, a grater, glasses, something boiling */
                     {M(POT, 0, KICK), M(POT, 2, KICK), M(POT, 4, TOM), M(POT, 6, TOM), M(POT, 8, TOM), M(POT, 10, TOM),
                      M(POT, 12, TOM), M(POT, 14, BELL), S(SLAPSTICK, 0, WOOD), S(WOODBLOCK, -7, WOOD),
                      S(WOODBLOCK, -3, WOOD), S(ANVIL, -5, BELL), S(ANVIL, 0, BELL), S(SHAKER, 0, SHAKE),
                      S(CABASA, 0, SHAKE), S(GUIRO, 0, SHAKE), S(RATCHET, 0, FX), M(GLASS, 0, BELL), M(GLASS, 3, BELL),
                      M(GLASS, 5, BELL), M(GLASS, 7, BELL), M(GLASS, 9, BELL), M(GLASS, 12, BELL), M(GLASS, 14, BELL),
                      M(GLASS, 16, BELL), M(BUBBLES, 0, FX), M(WHOOSH, 0, SHAKE)},
                     {M(POT, 0, KICK), S(SLAPSTICK, 0, WOOD), S(SHAKER, 0, SHAKE), S(GUIRO, 0, SHAKE),
                      S(SLAPSTICK, 0, WOOD), S(WOODBLOCK, -3, WOOD), S(SHAKER, 0, SHAKE), S(WOODBLOCK, 0, WOOD),
                      S(WOODBLOCK, -7, WOOD), M(POT, 8, TOM), S(ANVIL, 0, BELL)}},
    [KIT_SPACE] = {/* the Alien: zaps, boings, pops, whooshes, bubbles, sirens */
                   {M(808KICK, 2, KICK), M(BOING, 0, FX), M(BOING, 3, FX), M(BOING, 6, FX), M(ZAP, 0, FX), M(ZAP, 3, FX),
                    M(ZAP, 6, FX), M(ZAP, 10, FX), M(POP, 0, FX), M(POP, 3, FX), M(POP, 6, FX), M(POP, 9, FX),
                    M(BUBBLES, 0, FX), M(BUBBLES, 4, FX), M(WHOOSH, 0, SHAKE), M(WHOOSH, 6, SHAKE), S(FLEXATONE, 0, FX),
                    S(VIBRASLAP, 0, FX), S(SIREN, 0, FX), S(TRAIN, 0, FX), M(METALHAT, 12, HAT), M(CHIPTONE, 20, BELL),
                    M(GLASS, 12, BELL), S(WINDCHIME, 0, BELL), M(BELL, 6, BELL), S(BELLTREE, 0, BELL),
                    M(WHOOSH, 12, SHAKE)},
                   {M(808KICK, 2, KICK), M(POP, 3, FX), M(METALHAT, 0, HAT), M(WHOOSH, 6, SHAKE), M(ZAP, 6, FX),
                    M(POP, 9, FX), M(WHOOSH, 0, SHAKE), M(BOING, 6, FX), M(BOING, 0, FX), M(ZAP, 3, FX),
                    S(WINDCHIME, 0, BELL)}},
};
