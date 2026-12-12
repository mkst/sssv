#include <ultra64.h>
#include "common.h"

#ifdef PROFILE_DEMO
#include "debug/demo.h"
#endif

// External data referenced by this file.
extern s16  D_803A5560_7B6C10[4];
extern s16  D_803A5568_7B6C18[];
extern s16  D_803A5570_7B6C20[];
extern s16  D_803A5578_7B6C28[];
extern u8   D_803A47F4_7B5EA4[]; // 68 big?


// ========================================================
// definitions
// ========================================================

// used in func_80309F38_71B5E8
#pragma intrinsic sqrtf


void func_80362CC4_774374(Animal*);
void func_803633C4_774A74(Animal*);
void func_80305368_716A18(struct079 *);
void func_803071BC_71886C(void);

// ========================================================
// .bss
// ========================================================

struct079 D_803E4BE0;

// ========================================================
// .text
// ========================================================

// ESA: func_80078710
void func_80305250_716900(struct079_inner *arg0, Animal *animal, s16 distance, u8 arg3) {
    s16 i;
    u8 j;

    if (distance < 0) {
        distance = 0;
    }

    if (arg0->used == 0) {
        arg0->distance[0] = distance;
        arg0->animal[0] = animal;
        arg0->used++;
    }

    for (i = 0; i < arg0->used; i++) {
        if ((animal == arg0->animal[i])) {
            return;
        }
        if ((distance < arg0->distance[i])) {
            break;
        }
    }

    if (i < arg3) {
        if (i == arg0->used) {
            // append new stuff
            arg0->distance[i] = distance;
            arg0->animal[i] = animal;
            arg0->used++;
        } else {
            // move everything and insert stuff
            j = i;
            while (i < (arg3 - 1)) {
                arg0->animal[i+1] = arg0->animal[i];
                arg0->distance[i+1] = arg0->distance[i];
                i++;
            }
            arg0->animal[j] = animal;
            arg0->distance[j] = distance;

            if (arg0->used < arg3) {
                arg0->used++;
            }
        }
    }
}

// ESA: func_80078890
void func_80305368_716A18(struct079 *arg0) {

    s16 start_2;
    s16 end_2;      // sp84
    s16 start_1;
    s16 end_1;
    s32 pad2;
    s16 k;          // sp7A
    s16 j;          // sp78
    u16 idx;
    s32 dist;
    Animal *animal;
    CollisionNode *var_s5;
    u8 ai_behavior;
    s16 i;
    s16 x_pos;
    s16 z_pos;
    struct035 *temp_v1_4;
    s16 pad1;
    s16 max_height; // sp58
    s16 min_height; // sp56
#ifdef PROFILE_DEMO
    u32 scanStart;
    u32 visited = 0;
    u32 eligible = 0;
    u32 duplicates = 0;
    u32 primaryOutside = 0;
#endif


    if ((D_803D5524->class == 0x40) || (D_803D5524->waterClass & WATER_SWIM)) {
        max_height = D_803D5530->position.yPos.h + 0x190;
        min_height = D_803D5530->position.yPos.h - 0x1F4;
    } else {
        max_height = D_803D5530->position.yPos.h + 0xC8;
        min_height = D_803D5530->position.yPos.h - 0xC8;
    }

    x_pos = D_803D5530->position.xPos.h;
    z_pos = D_803D5530->position.zPos.h;

    start_2 = (s16)(x_pos >> 6) - 1;
    end_2   = (s16)(x_pos >> 6) + 1;

    start_1 = (s16)(z_pos >> 6) - 1;
    end_1 = (s16)(z_pos >> 6) + 1;

    // check within bounds
    if (start_2 < 0) {
        start_2 = 0;
    } else if (end_2 > 72) {
        end_2 = 72;
    }
    if (start_1 < 0) {
        start_1 = 0;
    } else if (end_1 > 128) {
        end_1 = 128;
    }

    start_2 = start_2 >> 4; // start 2
    end_2 = end_2 >> 4;     // end 2

    start_1 = start_1 >> 4; // start 1
    end_1 = end_1 >> 4;     // end 1

    for (i = 0; i < 3; i++) {
        arg0->unk0.distance[i] = arg0->unk1C.distance[i] = arg0->unk38.distance[i] = MAX_INT;
    }

    arg0->unk0.used = arg0->unk1C.used = arg0->unk38.used = 0;
    arg0->unk54 = arg0->distance = MAX_INT;
    arg0->unk60 = arg0->unk58 = NULL;

#ifdef PROFILE_DEMO
    scanStart = profile_demo_detail_begin();
#endif
    for (j = start_1; j <= end_1; j++) {
        for (k = start_2; k <= end_2; k++) {
            idx = (k + (j * 5));
            for (var_s5 = gCollisionGridHeads[idx].next; var_s5 != NULL; var_s5 = var_s5->next) {
#ifdef PROFILE_DEMO
                visited++;
#endif
                animal = var_s5->animal;
#ifdef PROFILE_DEMO
                // Count earlier registrations in this rectangle, including
                // entities whose primary node is outside the rectangle.
                {
                    s32 registration;
                    u16 cell = animal->collisionGridCells[0];

                    if (cell % 5 < start_2 || cell % 5 > end_2 ||
                        cell / 5 < start_1 || cell / 5 > end_1) {
                        primaryOutside++;
                    }
                    for (registration = 0; registration < 4; registration++) {
                        cell = animal->collisionGridCells[registration];
                        if (cell < idx && cell % 5 >= start_2 && cell % 5 <= end_2 &&
                            cell / 5 >= start_1 && cell / 5 <= end_1) {
                            duplicates++;
                            break;
                        }
                    }
                }
#endif
                temp_v1_4 = animal->unk16C;

                if (temp_v1_4->objectType < OB_TYPE_ANIMAL_OFFSET) {
                    // it's an object
                    if ((temp_v1_4->behaviourFlags.unk1 == 0) && (temp_v1_4->objectType != OBJECT_TELEPORTER_BASE) && (temp_v1_4->objectType != OBJECT_ENTRANCE_TELEPORTER) && (temp_v1_4->objectType != OBJECT_EXIT_TELEPORTER)) {
                        if ((temp_v1_4->objectCategory != 1) && (temp_v1_4->objectCategory != 9) && (temp_v1_4->orientationMode != 2) && (animal != D_803D552C->navTarget) && (animal != D_803D552C->unk320)) {
#ifdef PROFILE_DEMO
                            eligible++;
#endif
                            dist = ABS(animal->position.xPos.h - x_pos) + ABS(animal->position.zPos.h - z_pos);
                            dist = dist - D_803D5524->radius;
                            if (temp_v1_4->objectCategory == 2) {
                                if ((D_803D5524->animalType == RAT) || (D_803D5524->animalType == POLAR_BEAR) || (D_803D5524->animalType == HIPPO) || (D_803D5524->animalType == KING_RAT) || (D_803D5524->animalType == POLAR_TANK)) {
                                    if (animal->unk15C < 25) {
                                        dist = dist - (animal->unk30 + 100);
                                        func_80305250_716900(&arg0->unk38, animal, dist, 2);
                                    }
                                } else {
                                    dist = dist - (animal->unk30 + 100);
                                    func_80305250_716900(&arg0->unk1C, animal, dist, 2);
                                }
                            } else {
                                func_80305250_716900(&arg0->unk38, animal, dist, 2);
                            }
                        }
                    }
                } else if ((animal != (Animal*)D_803D5530) && (temp_v1_4->objectType != OB_TYPE_ANIMAL_OFFSET+EVO_TRANSFER)) {
                    // its an animal
                    if ((animal->position.yPos.h < max_height) && (min_height < animal->position.yPos.h)) {
#ifdef PROFILE_DEMO
                        eligible++;
#endif
                        if ((func_80362B00_7741B0(animal) != 0) || ((can_swim((Animal*)D_803D5530) != 0) && (func_80362B60_774210(animal) == 0))) {
                            ai_behavior = 0;
                        } else {
                            ai_behavior = get_ai_behaviour(D_803D5530->unk16C->objectType, animal->unk16C->objectType);
                        }

                        dist = ABS(animal->position.xPos.h - x_pos) + ABS(animal->position.zPos.h - z_pos);
                        dist = dist - (D_803D5524->radius);
                        dist = dist - animal->unk16C->radius;
                        if (dist < 0) {
                            dist = 0;
                        }

                        switch (ai_behavior) {
                        case AI_IGNORE: // 0
                            func_80305250_716900(&arg0->unk38, animal, dist, 2);
                            break;
                        case AI_FLEE: // 1
                            if (D_803D552C->aiFlags & AI_FLAG_CAN_FLEE) {
                                func_80305250_716900(&arg0->unk1C, animal, dist, 2);
                            }
                            func_80305250_716900(&arg0->unk38, animal, dist, 2);
                            break;
                        case AI_ATTACK: // 2
                            if (D_803D552C->aiFlags & AI_FLAG_CAN_ATTACK) {
                                if (dist < arg0->unk54) {
                                    arg0->unk54 = dist;
                                    arg0->unk58 = animal;
                                }
                            } else {
                                func_80305250_716900(&arg0->unk38, animal, dist, 2);
                            }
                            break;
                        case AI_SAME_ANIMAL: // 3
                            func_80305250_716900(&arg0->unk38, animal, dist, 2);
                            break;
                        case AI_HERD: // 4
                            if (D_803D552C->aiFlags & AI_FLAG_HERD_OR_FOLLOW) {
                                func_80305250_716900(&arg0->unk0, animal, dist, 2);
                            } else {
                                func_80305250_716900(&arg0->unk38, animal, dist, 2);
                            }
                            break;
                        case AI_LEAD_HERD: // 5
                            if (D_803D552C->aiFlags & AI_FLAG_HERD_OR_FOLLOW) {
                                if (dist < arg0->distance) {
                                    arg0->distance = dist;
                                    arg0->unk60 = animal;
                                    arg0->unk64 = 0; // isFollowing?
                                }
                            } else {
                                func_80305250_716900(&arg0->unk38, animal, dist, 2);
                            }
                            break;
                        case AI_FOLLOWER: // 6
                            if (dist < arg0->distance) {
                                arg0->distance = dist;
                                arg0->unk60 = animal;
                                arg0->unk64 = 1; // isFollowing?
                            }
                            break;
                        case AI_LEADER: // 7
                            break;
                        case AI_INVISIBLE: // 8
                            break;
                        }
                    }
                }
            }
        }
    }
#ifdef PROFILE_DEMO
    profile_demo_nav_scan(scanStart, visited, eligible, D_803D553C, duplicates, primaryOutside);
#endif
}

// ESA: func_80078EAC
s32 func_80305A70_717120(s16 arg0, s16 arg1, s32 arg2, s16 arg3, u8 arg4) {
    u8 sp4F;
    u8 sp4E;

    s16 var_v1;
    s32 sp30;
    s16 tmp2;
    s16 tmp1;
    u8 sp43;

    s32 temp_t8;
    s32 sp20;
    s32 sp1C;
#ifdef AVOID_UB
    if (arg4 >= 4) {
        return 1;
    }
    // Treat an otherwise unclassified steep drop as blocked.
    sp43 = 1;
#endif

    switch (arg4) {
    case 0:
        sp4F = 3;
        sp4E = 1;
        break;
    case 1:
        sp4F = 2;
        sp4E = 1;
        break;
    case 2:
        sp4F = 2;
        sp4E = 0;
        break;
    case 3:
        sp4F = 3;
        sp4E = 0;
        break;
    }

    tmp1 = D_803A5560_7B6C10[arg4] * arg3;
    tmp2 = D_803A5568_7B6C18[arg4] * arg3;

    sp20 = arg0 + tmp1;
    sp1C = arg1 + tmp2;

    if (D_803C0740[sp20 >> 6][sp1C >> 6].unk3 != 0) {
        temp_t8 = (arg2 - func_80310F58_722608(sp20, sp1C)) >> 0x10;

        if (ABS(temp_t8) < 49) {
            if ((D_803D552C->aiFlags & AI_FLAG_ALLOW_STEEP_NAVIGATION) &&
                (D_803C0740[sp20 >> 6][sp1C >> 6].unk5 & (0x10 << (sp4F ^ 1))) &&
                (D_803C0740[sp20 >> 6][sp1C >> 6].unk5 & (0x10 << (sp4E ^ 1)))) {
                sp43 = 1;
            } else {
                sp43 = 0;
            }
        } else if ((D_803D552C->aiFlags & AI_FLAG_ALLOW_STEEP_NAVIGATION) &&
                   (D_803C0740[sp20 >> 6][sp1C >> 6].unk5 & (1 << (sp4F ^ 1))) &&
                   (D_803C0740[sp20 >> 6][sp1C >> 6].unk5 & (1 << (sp4E ^ 1))) &&
                   (ABS(temp_t8) <= ((D_803E1D30[(D_803C0740[sp20 >> 6][sp1C >> 6].unk3)].unk2) * 8))) {
            sp43 = 1;
        } else {
            temp_t8 = (sample_ground_height_at_xz(sp20, sp1C) - sample_ground_height_at_xz(arg0, arg1)) >> 0x10;
            if (ABS(temp_t8) < 97) {
                sp43 = 0;
            } else if ((D_803D552C->aiFlags & AI_FLAG_ALLOW_STEEP_NAVIGATION) && (temp_t8 < 0)) {
                sp43 = 1;
            }
      }
    } else {
        temp_t8 = (arg2 - sample_ground_height_at_xz(sp20, sp1C)) >> 0x10;
        if (ABS(temp_t8) < 97) {
            sp43 = 0;
        } else {
            sp43 = 1;
        }
    }
    return sp43;
}

// ESA: func_800791C4
s32 func_80305DA4_717454(s16 arg0, s16 arg1, s32 arg2, s16 arg3, u8 arg4) {
    s32 pad;

    s32 sp28;
    s32 sp24;
    s32 var_a1;
    s32 temp_t9;
    s16 tmp2;
    s16 water_level;
    s16 tmp;

    Animal *animal;
    CollisionNode *var_a1_4;
#ifdef AVOID_UB
    Animal *sp50 = NULL;
#else
    Animal *sp50; // uninitialised?!
#endif

    tmp = D_803A5570_7B6C20[arg4] * arg3;
    sp28 = arg0 + tmp;

    tmp2 = D_803A5578_7B6C28[arg4] * arg3;
    sp24 = arg1 + tmp2;

    water_level = GET_WATER_LEVEL(D_803C0740, sp28, sp24) * 4;
    if ((D_803D5524->waterClass & WATER_SWIM) && (water_level <= 0)) {
        return 1;
    }

    if (D_803C0740[(sp28 >> 6) + 0][(sp24 >> 6) + 0].unk3 != 0) {
        var_a1 = func_80310F58_722608(sp28, sp24);
        if ((D_803D5524->waterClass & (WATER_SWIM|WATER_FLOAT))) {
            if (var_a1 < (water_level << 0x10)) {
                var_a1 = (water_level << 0x10);
                if (D_803D5524->waterClass & (WATER_DAMAGE|WATER_DAMAGE_X2)) {
                    return 1;
                }
            }
        }

        temp_t9 = (arg2 - var_a1) >> 0x10;
        if (ABS(temp_t9) < 0x31) {
            if (((D_803D552C->aiFlags & AI_FLAG_ALLOW_STEEP_NAVIGATION)) && ((D_803C0740[(sp28 >> 6)+0][(sp24 >> 6)+0].unk5 & (0x10 << (arg4 ^ 1))))) {
                return 1;
            }
            return 0;
        }
        if ((D_803D552C->aiFlags & AI_FLAG_ALLOW_STEEP_NAVIGATION) && ((D_803C0740[(sp28 >> 6)+0][(sp24 >> 6)+0].unk5 & (1 << (arg4 ^ 1))))) {
            if ((D_803E1D30[D_803C0740[(sp28 >> 6)+0][(sp24 >> 6)+0].unk3].unk2 * 8) >= ABS(temp_t9)) {
                return 1;
            }
        }
        var_a1 = sample_ground_height_at_xz(sp28, sp24);
        if ((D_803D5524->waterClass & (WATER_SWIM|WATER_FLOAT)) &&
            (var_a1 < (water_level << 0x10)) &&
            (D_803D5524->waterClass & (WATER_DAMAGE|WATER_DAMAGE_X2))) {
            return 1;
        }

        temp_t9 = (sample_ground_height_at_xz(sp28, sp24) - sample_ground_height_at_xz(arg0, arg1)) >> 0x10;
        if (ABS(temp_t9) < 97) {
            return 0;
        }
        if ((D_803D552C->aiFlags & AI_FLAG_ALLOW_STEEP_NAVIGATION) && (temp_t9 < 0)) {
            return 1;
        }
    } else {

        var_a1 = sample_ground_height_at_xz(sp28, sp24);
        if (D_803D5524->waterClass & WATER_SWIM) {
            if (var_a1 >= arg2) {
                return 1;
            }
            return 0;
        }
        if (((D_803D5524->waterClass & (WATER_SWIM|WATER_FLOAT)) != 0) && (var_a1 < (water_level << 0x10))) {
            var_a1 = (water_level << 0x10);
            if (D_803D5524->waterClass & (WATER_DAMAGE|WATER_DAMAGE_X2)) {
                return 1;
            }
        }

        temp_t9 = (arg2 - var_a1) >> 0x10;
        if (ABS(temp_t9) < 97) {
            return 0;
        }
        if (temp_t9 < 0) {
            return 1;
        }
    }

    if (((D_803D552C->aiFlags & AI_FLAG_COLLIDE_WITH_STATIC) == 0) && ((D_803D5524->waterClass & WATER_SWIM) == 0)) {
        return 0;
    }

    for (var_a1_4 = gCollisionGridHeads[(s16) ((arg0 >> 0xA) + ((arg1 >> 0xA) * 5))].next; var_a1_4 != NULL; var_a1_4 = var_a1_4->next) {
        animal = var_a1_4->animal;
        if ((animal->unk16C->behaviourFlags.unk1) && (animal != sp50) && (animal->xVelocity.h == 0) && (animal->zVelocity.h == 0) && (animal->yVelocity.h == 0)) {

            if (ABS((animal->position.yPos.w + (animal->unk42 << 0x10)) - arg2) <= FTOFIX32(16.0)) {
                switch (arg4) {
                case 0:
                    if ((ABS(animal->position.zPos.h - arg1) < (animal->unk32 >> 1)) &&
                        ((arg0 - (arg3 >> 1)) < (animal->position.xPos.h + animal->unk30 + 2))) {
                        return 0;
                    }
                    break;
                case 1:
                    if ((ABS(animal->position.zPos.h - arg1) < (animal->unk32 >> 1)) &&
                        ((arg0 + (arg3 >> 1)) > ((animal->position.xPos.h - animal->unk30) - 2))) {
                        return 0;
                    }
                    break;
                case 2:
                    if ((ABS(animal->position.xPos.h - arg0) < (animal->unk30 >> 1)) &&
                        ((arg1 - (arg3 >> 1)) < (animal->position.zPos.h + animal->unk32 + 2))) {
                        return 0;
                    }
                    break;
                case 3:
                    if ((ABS(animal->position.xPos.h - arg0) < (animal->unk30 >> 1)) &&
                        ((arg1 + (arg3 >> 1)) > ((animal->position.zPos.h - animal->unk32) - 2))) {
                        return 0;
                    }
                    break;
                }
            }
        }
    }
    return 1;
}

// ESA: func_80079984
s16 func_803064BC_717B6C(s16 arg0, s16 arg1, s32 arg2, s16 arg3, s16 arg4) {
    u8 i;
    s16 phi_s1;
    s16 res;
    Animal *temp_v0;

    temp_v0 = D_803D5530->unk6C;
    if ((temp_v0 != NULL) && (temp_v0->unk16C->behaviourFlags.unk1) && ((temp_v0->xVelocity.w | temp_v0->zVelocity.w | (temp_v0->yVelocity.w != 0)) != 0)) {
        return 0xF;
    }

    res = 0;
    i = 0;

    phi_s1 = 1;
    while (i < 4) {
        if (func_80305DA4_717454(arg0, arg1, arg2, arg4, i)) {
            res |= phi_s1;
        }
        i++; phi_s1 = phi_s1 << 1; // required for instruction order
    }

    return res;
}

// ESA: func_80079A84
s16 func_803065F0_717CA0(s16 arg0, s16 arg1, s32 arg2, s16 arg3, s16 arg4) {

    if ((arg3 != 0x40) || ((D_803D5530->unk6C != NULL) && (D_803D5530->unk6C->unk16C->behaviourFlags.unk1))) { //  & 0x4000
        return 0;
    }

    switch (arg4) {
    case 0:
        if ((func_80305A70_717120(arg0, arg1, arg2, arg3, 3) == 0) && (func_80305A70_717120(arg0, arg1, arg2, arg3, 1) != 0) && (func_80305DA4_717454(arg0 - arg3, arg1, arg2, arg3, 0) != 0) && (func_80305DA4_717454(arg0, arg1 + arg3, arg2, arg3, 3) != 0)) {
            return 6;
        }
        if ((func_80305A70_717120(arg0, arg1, arg2, arg3, 0) == 0) && (func_80305A70_717120(arg0, arg1, arg2, arg3, 2) != 0) && (func_80305DA4_717454(arg0 + arg3, arg1, arg2, arg3, 1) != 0) && (func_80305DA4_717454(arg0, arg1 + arg3, arg2, arg3, 3) != 0)) {
            return 5;
        }
        if ((func_80305A70_717120(arg0, arg1, arg2, arg3, 1) == 0) && (func_80305A70_717120(arg0, arg1, arg2, arg3, 3) != 0) && (func_80305DA4_717454(arg0 + arg3, arg1, arg2, arg3, 1) != 0) && (func_80305DA4_717454(arg0, arg1 - arg3, arg2, arg3, 2) != 0)) {
            return 9;
        }
        if ((func_80305A70_717120(arg0, arg1, arg2, arg3, 2) == 0) && (func_80305A70_717120(arg0, arg1, arg2, arg3, 0) != 0) && (func_80305DA4_717454(arg0 - arg3, arg1, arg2, arg3, 0) != 0) && (func_80305DA4_717454(arg0, arg1 - arg3, arg2, arg3, 2) != 0)) {
            return 0xA;
        }
        return 0; // !!
        break;
    case 1:
        if (func_80305DA4_717454(arg0 + arg3, arg1, arg2, arg3, 1) != 0) {
            return 1;
        }
        else if ((func_80305DA4_717454(arg0, (s16) (arg1 + arg3), arg2, arg3, 3) != 0) && (func_80305A70_717120(arg0 + arg3, arg1, arg2, arg3, 1) != 0)) {
            return 5;
        }
        else if ((func_80305DA4_717454(arg0, (s16) (arg1 - arg3), arg2, arg3, 2) != 0) && (func_80305A70_717120(arg0 + arg3, arg1, arg2, arg3, 0) != 0)) {
            return 9;
        }
        break;
    case 2:
        if (func_80305DA4_717454(arg0 - arg3, arg1, arg2, arg3, 0) != 0) {
            return 2;
        }
        if ((func_80305DA4_717454(arg0, (s16) (arg1 + arg3), arg2, arg3, 3) != 0) && (func_80305A70_717120(arg0 - arg3, arg1, arg2, arg3, 2) != 0)) {
            return 6;
        }
        if ((func_80305DA4_717454(arg0, (s16) (arg1 - arg3), arg2, arg3, 2) != 0) && (func_80305A70_717120(arg0 - arg3, arg1, arg2, arg3, 3) != 0)) {
            return 0xA;
        }
        break;
    case 3:
        return 0;
        break;
    case 4:
        if (func_80305DA4_717454(arg0, arg1 + arg3, arg2, arg3, 3) != 0) {
            return 4;
        }
        if ((func_80305DA4_717454(arg0 - arg3, arg1, arg2, arg3, 0) != 0) && (func_80305A70_717120(arg0, arg1 + arg3, arg2, arg3, 0) != 0)) {
            return 6;
        }
        if ((func_80305DA4_717454(arg0 + arg3, arg1, arg2, arg3, 1) != 0) && (func_80305A70_717120(arg0, arg1 + arg3, arg2, arg3, 3) != 0)) {
            return 5;
        }
        break;
    case 5:
        if ((func_80305A70_717120(arg0, arg1, arg2, arg3, 0) == 0) && (((func_80305DA4_717454(arg0 + arg3, arg1 + arg3, arg2, arg3, 1) != 0)) || (func_80305DA4_717454(arg0 + arg3, arg1 + arg3, arg2, arg3, 3) != 0))) {
            return 5;
        }
        break;
    case 6:
        if ((func_80305A70_717120(arg0, arg1, arg2, arg3, 3) != 0) || (((func_80305DA4_717454(arg0 - arg3, arg1 + arg3, arg2, arg3, 0) == 0)) && (func_80305DA4_717454(arg0 - arg3, arg1 + arg3, arg2, arg3, 3) == 0))) {
            // fallthrough to case 7?
        } else {
            break;
        }
    case 7:
        return 0;
        break;
    case 8:
        if (func_80305DA4_717454(arg0, arg1 - arg3, arg2, arg3, 2) != 0) {
            return 8;
        }
        if ((func_80305DA4_717454(arg0 - arg3, arg1, arg2, arg3, 0) != 0) && (func_80305A70_717120(arg0, arg1 - arg3, arg2, arg3, 1) != 0)) {
            return 0xA;
        }
        if ((func_80305DA4_717454(arg0 + arg3, arg1, arg2, arg3, 1) != 0) && (func_80305A70_717120(arg0, arg1 - arg3, arg2, arg3, 2) != 0)) {
            return 9;
        }
        break;
    case 9:
        if ((func_80305A70_717120(arg0, arg1, arg2, arg3, 1) != 0) || (((func_80305DA4_717454(arg0 + arg3, arg1 - arg3, arg2, arg3, 1) == 0)) && (func_80305DA4_717454(arg0 + arg3, arg1 - arg3, arg2, arg3, 2) == 0))) {
            // fallthrough to case 10
        } else {
            break; // break also works
        }
    case 10:
    // fallthrough
        if ((func_80305A70_717120(arg0, arg1, arg2, arg3, 2) != 0) || (((func_80305DA4_717454(arg0 - arg3, arg1 - arg3, arg2, arg3, 0) == 0)) && (func_80305DA4_717454(arg0 - arg3, arg1 - arg3, arg2, arg3, 2) == 0))) {
            // else fallthrough
        } else {
            break;
        }
    case 11:
        return 0;
    case 12:
        return 0;
    case 13:
        return 0;
    case 14:
        return 0;
    case 15:
        return 0;
    }

    return 0;
}

// ESA: func_8007A280
void func_803071BC_71886C(void) {

    s16 i;          // spD6
    Animal *animal;
    s32 temp_v1_2;  //spCC
    s16 temp_v0_17;
    s16 var_a0;
    s16 yRotation;
    struct039 spBC; // spBC
    struct039 spB4; // spB4
    s32 var_t1;     // spB0
    s32 var_t2;     // spAC
    s32 minDist;
    s32 var_a2;     // spA4
    s16 var_s2;
    struct079 *new_var; // sp9C
    s16 yOffset;        // sp9A
    s16 curDiff;
    s16 temp_t8_2;
    s16 temp_t7;
    s16 var_s5;
    s16 delta;
    s16 yRotation2; // sp8E
    u8 var_v1_3;    // sp8D
    s16 var_s1;     // sp8A
    s16 var_s0;     // sp88
    s16 sp86;       // sp86
    s16 sp84;       // sp84
    s16 maxDist;    // sp82
    s16 var_v0_5;
    s32 defaultYRotation;
    s16 xPos;
    s16 zPos;
    s32 pad3;
    s32 pad4;

    new_var = &D_803E4BE0;

    xPos = D_803D5530->position.xPos.h;
    zPos = D_803D5530->position.zPos.h;

    var_t1 = 0;
    var_t2 = 0;

    if (D_803D5524->waterClass & WATER_SWIM) {
        var_s5 = 10;
        yOffset = ((GET_WATER_LEVEL(D_803C0740, D_803D5530->position.xPos.h, D_803D5530->position.zPos.h) * 4) + (func_80310EE4_722594(D_803D5530->position.xPos.h, D_803D5530->position.zPos.h, D_803D5530->unk160) >> 0x10)) >> 1;
    } else if (D_803D5524->class & CLASS_FLYING) {
        var_s5 = 10;
        yOffset = -200;
    } else {
        var_s5 = -1;
        yOffset = 0;
    }

    if (D_803D552C->navMode != NAV_MODE_NONE) {
        switch (D_803D552C->navMode) {
        case NAV_MODE_NONE:
            break;
        case NAV_MODE_SCRIPTED_VECTOR:
            spBC.unk0 = SINB(D_803D552C->navHeadingDegrees);
            spBC.unk4 = COSB(D_803D552C->navHeadingDegrees);

            yOffset = D_803D552C->navTargetY;

            if (var_s5 < D_803D552C->navTimer) {
                var_s5 = D_803D552C->navTimer;
            }

            func_80304EC4_716574(&spBC, &spB4);
            var_t2 = (spB4.unk0 << 7) >> 8;
            var_t1 = (spB4.unk4 << 7) >> 8;
            break;
        case NAV_MODE_TOWARDS_TARGET:
            yOffset = D_803D552C->navTargetY;

            spBC.unk0 = D_803D552C->navTargetX - xPos;
            spBC.unk4 = D_803D552C->navTargetZ - zPos;

            if (var_s5 < D_803D552C->navTimer) {
                var_s5 = D_803D552C->navTimer;
            }
            if ((D_803D5524->class == CLASS_POGO) && (var_s5 > 8)) {
                if (calculate_hypotenuse(&spBC) < 0x100) {
                    var_s5 = 8;
                }
            }

            func_80304EC4_716574(&spBC, &spB4);
            var_t2 = (spB4.unk0 << 7) >> 8;
            var_t1 = (spB4.unk4 << 7) >> 8;
            break;
        case NAV_MODE_AWAY_FROM_TARGET:
            yOffset = D_803D552C->navTargetY;

            spBC.unk0 = -(D_803D552C->navTargetX - xPos);
            spBC.unk4 = -(D_803D552C->navTargetZ - zPos);

            if (var_s5 < D_803D552C->navTimer) {
                var_s5 = D_803D552C->navTimer;
            }

            func_80304EC4_716574(&spBC, &spB4);
            var_t2 = (spB4.unk0 << 7) >> 8;
            var_t1 = (spB4.unk4 << 7) >> 8;
            break;
        }
    }

    if ((D_803D552C->navState != NAVIGATION_STATE_FOLLOW_TARGET) &&
        ((D_803D552C->navState != NAVIGATION_STATE_SCRIPTED) || (D_803D552C->navSpeedSetting != -1)) &&
        ((new_var->distance < 0x280) && (D_803D552C->aiFlags & AI_FLAG_HERD_OR_FOLLOW))) {
        if (new_var->unk60 != D_803D552C->aiTarget) {
            spBC.unk0 = new_var->unk60->position.xPos.h - xPos;
            spBC.unk4 = new_var->unk60->position.zPos.h - zPos;

            if (new_var->distance < 12) {
                func_80304EC4_716574(&spBC, &spB4);

                var_t2 -= ((spB4.unk0 * 192) >> 8);
                var_t1 -= ((spB4.unk4 * 192) >> 8);

                var_a0 = (((12 - new_var->distance) * 16) / 12); // aka * 1.3333333333333333

                if (var_s5 < var_a0) {
                    var_s5 = var_a0;
                }
            } else if ((D_803D552C->navMode == NAV_MODE_NONE) && (new_var->distance > 76)) {
                s32 tmp;
                func_80304EC4_716574(&spBC, &spB4);

                var_t2 += ((spB4.unk0 * 160) >> 8);
                var_t1 += ((spB4.unk4 * 160) >> 8);

                tmp = (new_var->distance - 76);
                var_a0 = ((tmp * 6) / 141) + 14;
                if (var_a0 > 20) {
                    var_a0 = 20;
                }
                if (var_s5 < var_a0) {
                    var_s5 = var_a0;
                }
            }
        }
    }

    if ((D_803D552C->navState != NAVIGATION_STATE_FOLLOW_TARGET) &&
        ((D_803D552C->navState != NAVIGATION_STATE_SCRIPTED) || (D_803D552C->navSpeedSetting != -1)) &&
        ((new_var->unk0.used != 0) && (D_803D552C->aiFlags & AI_FLAG_HERD_OR_FOLLOW))) {
        for (i = 0; i < new_var->unk0.used; i++) {
            animal = new_var->unk0.animal[i];
            if (animal == D_803D552C->aiTarget) {
                // maybe debug?
                continue;
            } else {
                temp_v1_2 = new_var->unk0.distance[i];
                spBC.unk0 = animal->position.xPos.h - xPos;
                spBC.unk4 = animal->position.zPos.h - zPos;
                if (temp_v1_2 < 0x140) {
                    if (temp_v1_2 < 0x40) {
                        func_80304EC4_716574(&spBC, &spB4);

                        var_t2 -= ((0xC0 - ((temp_v1_2 * 0xC0) / 64)) * spB4.unk0) >> 8;
                        var_t1 -= ((0xC0 - ((temp_v1_2 * 0xC0) / 64)) * spB4.unk4) >> 8;

                        temp_t8_2 = (((-temp_v1_2) * 10) + 640) / 64;
                        if (var_s5 < temp_t8_2) {
                            var_s5 = temp_t8_2;
                        }
                    } else if ((D_803D552C->navMode == NAV_MODE_NONE) && (temp_v1_2 > 0x80)) {
                        if (temp_v1_2 > 0x100) {
                            var_a2 = (0x5000 - (temp_v1_2 << 6)) / 64;
                        } else {
                            var_a2 = 0x40;
                        }

                        func_80304EC4_716574(&spBC, &spB4);

                        var_t2 += (var_a2 * spB4.unk0) >> 8;
                        var_t1 += (var_a2 * spB4.unk4) >> 8;

                        var_a0 = ((temp_v1_2 * 16) - 2048) / 96;
                        if (var_a0 > 16) {
                            var_a0 = 0x10;
                        }
                        if (var_s5 < var_a0) {
                            var_s5 = var_a0;
                        }
                    }
                }
            }
        }
    }

    D_803D552C->unk28A = 0;
    if (D_803D552C->aiFlags & AI_FLAG_CAN_FLEE) {
        for (i = 0; i < new_var->unk1C.used; i++) {
            animal = new_var->unk1C.animal[i];
            if (animal != D_803D552C->aiTarget) {
                temp_v1_2 = new_var->unk1C.distance[i];
                spBC.unk0 = animal->position.xPos.h - xPos;
                spBC.unk4 = animal->position.zPos.h - zPos;
                if (temp_v1_2 < 0x180) {
                    D_803D552C->unk28A = 1;
                    func_80304EC4_716574(&spBC, &spB4);

                    var_t2 -= ((((384 - temp_v1_2) * 384) / 384) * spB4.unk0) >> 8;
                    var_t1 -= ((((384 - temp_v1_2) * 384) / 384) * spB4.unk4) >> 8;
                    if (var_s5 < 0x10) {
                        var_s5 = 0x10;
                    }
                }
            }
        }
    }

    if ((D_803D552C->navState != NAVIGATION_STATE_FOLLOW_TARGET) &&
        ((D_803D552C->navState != NAVIGATION_STATE_SCRIPTED) || (D_803D552C->navSpeedSetting != -1)) &&
        (D_803D552C->aiFlags & AI_FLAG_AVOID_NEUTRAL_ANIMALS)) {
        for (i = 0; i < new_var->unk38.used; i++) {
            animal = new_var->unk38.animal[i];
            if ((animal == D_803D552C->aiTarget) || (animal == D_803D552C->navTarget)) {
                continue;
            } else {
                temp_v1_2 = new_var->unk38.distance[i];
                spBC.unk0 = animal->position.xPos.h - xPos;
                spBC.unk4 = animal->position.zPos.h - zPos;
                if (temp_v1_2 < 0x80) {
                    func_80304EC4_716574(&spBC, &spB4);

                    var_t2 = var_t2 - (((192 - ((temp_v1_2 * 192) / 128)) * spB4.unk0) >> 8);
                    var_t1 = var_t1 - (((192 - ((temp_v1_2 * 192) / 128)) * spB4.unk4) >> 8);

                    temp_t7 = ((-temp_v1_2 * 10) + 1280) / 128;
                    if (var_s5 < temp_t7) {
                        var_s5 = temp_t7;
                    }
                }
            }
        }
    }

    if ((D_803D5524->class != CLASS_FLYING) && (D_803D5524->class != CLASS_BIRD) && (D_803D5524->class != CLASS_HELI) && (D_803D552C->aiFlags & (AI_FLAG_COLLIDE_WITH_STATIC | AI_FLAG_ALLOW_STEEP_NAVIGATION))) {
        if ((D_803D5530->unk6C != NULL) && (D_803D5530->unk6C->unk16C->behaviourFlags.unk1)) { //  & 0x4000
            sp86 = D_803D5530->unk6C->unk30 * 2;
            sp84 = (D_803D5530->unk6C->unk30 * 2) - 1;
            maxDist = ((sp86 * 5) >> 6);
            var_s1 = D_803D5530->unk6C->position.xPos.h;
            var_s0 = D_803D5530->unk6C->position.zPos.h;
        } else {
            sp86 = 0x40;
            sp84 = 0x3F;
            maxDist = 5;
            // align to 64 (+32)
            var_s1 = (xPos & ~0x3F) + 0x20;
            var_s0 = (zPos & ~0x3F) + 0x20;
        }

        var_v1_3 = func_803064BC_717B6C(var_s1, var_s0, D_803D5530->position.yPos.w, D_803D5530->unk160, sp86);

        if ((D_803D5530->unk6C == NULL) || ((!D_803D5530->unk6C->unk16C->behaviourFlags.unk1))) { //  << 0x11 >= 0
            temp_v0_17 = func_803065F0_717CA0(var_s1, var_s0, D_803D5530->position.yPos.w, sp86, var_v1_3);
            if (temp_v0_17 != 0) {
                sp86 = 0x48;
                sp84 = 0x47;
                maxDist = 0xA;
                // align to 64
                var_s1 = xPos & ~0x3F;
                var_s0 = zPos & ~0x3F;

                if (temp_v0_17 & 4) {
                    var_s0 += 64;
                }
                if (temp_v0_17 & 1) {
                    var_s1 += 64;
                }
                var_v1_3 = func_803064BC_717B6C(var_s1, var_s0, D_803D5530->position.yPos.w, D_803D5530->unk160, sp86);
            }
        }
    } else {
        var_v1_3 = 0;
    }

    if ((var_t2 | var_t1) == 0) {
        yRotation2 = D_803D5530->yRotation;
    } else {
        yRotation2 = (atan2_deg_s16(var_t2, var_t1) << 8) / 360;
    }
    var_s2 = -1;

    switch (var_v1_3) {
    case 0:
        break;

    case 1:
        if ((func_80305A70_717120(var_s1, var_s0, D_803D5530->position.yPos.w, sp86, 0)) ||
            (func_80305A70_717120(var_s1, var_s0, D_803D5530->position.yPos.w, sp86, 1))) {
            if ((yRotation2 >= 0x60) || (yRotation2 < 0x21)) {
                goto case_3;
            } else {
                goto case_13;
            }

        } else {
            if ((var_s1 < xPos) || (yRotation2 < 0x80)) {
                var_t2 = var_t2 + 0x280;
                yRotation2 = (atan2_deg_s16(var_t2, var_t1) << 8) / 360;
                if (var_s5 < 0xA) {
                    var_s5 = 0xA;
                }
            } else {
                var_s2 = 0x428;
            }
        }
        break;

    case 2:
        if ((func_80305A70_717120(var_s1, var_s0, D_803D5530->position.yPos.w, sp86, 3) != 0) ||
            (func_80305A70_717120(var_s1, var_s0, D_803D5530->position.yPos.w, sp86, 2) != 0)) {
            if ((yRotation2 < 0xA0) || (yRotation2 >= 0xE0)) {
                goto case_3;
            } else {
                goto case_14;
            }
        } else {
            if ((xPos < var_s1) || (yRotation2 >= 0x80)) {
                var_t2 = var_t2 - 0x280;
                yRotation2 = (atan2_deg_s16(var_t2, var_t1) << 8) / 360;
                if (var_s5 < 0xA) {
                    var_s5 = 0xA;
                }
            } else {
                var_s2 = 0x4A8;
            }
        }
        break;

    case 3:
case_3:
        if ((yRotation2 < 0x40) || (yRotation2 >= 0xC0)) {
            if (xPos < (var_s1 - maxDist)) {
                var_s2 = 0x408;
            } else if ((var_s1 + maxDist) < xPos) {
                var_s2 = 0x4C8;
            } else {
                var_s2 = 0;
            }
        } else if (xPos < (var_s1 - maxDist)) {
            var_s2 = 0x448;
        } else if ((var_s1 + maxDist) < xPos) {
            var_s2 = 0x488;
        } else {
            var_s2 = 0x80;
        }
        break;

    case 4:
        if ((func_80305A70_717120(var_s1, var_s0, D_803D5530->position.yPos.w, sp86, 3) != 0) ||
            (func_80305A70_717120(var_s1, var_s0, D_803D5530->position.yPos.w, sp86, 0) != 0)) {
            if ((yRotation2 >= 0x20) && (yRotation2 < 0xE0)) {
                goto case_12;
            } else {
                goto case_7;
            }
        } else {
            if ((var_s0 < zPos) || (yRotation2 < 0x40) || (yRotation2 >= 0xC0)) {
                var_t1 = var_t1 + 0x280;
                yRotation2 = (atan2_deg_s16(var_t2, var_t1) << 8) / 360;
                if (var_s5 < 0xA) {
                    var_s5 = 0xA;
                }
            } else {
                var_s2 = 1000;
            }
        }
        break;

    case 5:
        if (func_80305A70_717120(var_s1, var_s0, D_803D5530->position.yPos.w, sp86, 0) != 0) {
            if ((ABS(xPos - var_s1) < maxDist) && (ABS(zPos - var_s0) < maxDist)) {
                if ((yRotation2 < 0x20) || (yRotation2 >= 0xA0)) {
                    var_s2 = 0;
                } else {
                    var_s2 = 0x40;
                }
            } else {
                if (((((sp84 - xPos) + var_s1) - (sp86 >> 1)) + ((zPos - var_s0) + (sp86 >> 1))) >= sp84) {
                    if ((yRotation2 < 0x20) || (yRotation2 >= 0xA0)) {
                        if (xPos < (var_s1 - maxDist)) {
                            // goto block_205;
                            var_s2 = 0x408;
                        }
                        else if ((var_s1 + maxDist) < xPos) {
                            var_s2 = 0x4C8;
                        } else {
                            var_s2 = 0;
                        }
                    } else {
                        var_s2 = ((atan2_deg_s16(var_s1 - xPos, var_s0 - zPos) << 8) / 360) + 1000;
                    }
                } else if ((yRotation2 >= 0x20) && (yRotation2 < 0xA0)) {
                    if (zPos < (var_s0 - maxDist)) {
                        var_s2 = 0x408;
                    }
                    else if ((var_s0 + maxDist) < zPos) {
                        var_s2 = 0x448;
                    } else {
                        var_s2 = 0x40;
                    }
                } else {
                    var_s2 = ((atan2_deg_s16(var_s1 - xPos, var_s0 - zPos) << 8) / 360) + 1000;
                }
            }
        } else if ((var_s1 < xPos) && (var_s0 < zPos)) {
            var_t1 = var_t1 + 0x280;
            var_t2 = var_t2 + 0x280;
            yRotation2 = (atan2_deg_s16(var_t2, var_t1) << 8) / 360;
            if (var_s5 <= 0xA) {
                var_s5 = 0xA;
            }
        } else {
            var_s2 = 0x408;
        }
        break;

    case 6:
        if (func_80305A70_717120(var_s1, var_s0, D_803D5530->position.yPos.w, sp86, 3) != 0) {
            if ((ABS(xPos - var_s1) < maxDist) && (ABS(zPos - var_s0) < maxDist)) {
                if ((yRotation2 < 0x60) || (yRotation2 >= 0xE0)) {
                    var_s2 = 0;
                } else {
                    var_s2 = 0xC0;
                }
            } else {
                if (((xPos - var_s1) + (sp86 >> 1) + (zPos - var_s0) + (sp86 >> 1)) >= sp84) {
                    if ((yRotation2 < 0x60) || (yRotation2 >= 0xE0)) {
                        if (xPos < (var_s1 - maxDist)) {
                            var_s2 = 0x408;
                        } else {
                            if ((var_s1 + maxDist) < xPos) {
                                var_s2 = 0x4C8;
                            } else {
                                var_s2 = 0;
                            }
                        }
                    } else {
                        var_s2 = ((atan2_deg_s16(var_s1 - xPos, var_s0 - zPos) << 8) / 360) + 1000;
                    }
                } else if ((yRotation2 >= 0x60) && (yRotation2 < 0xE0)) {
                    if (zPos < (var_s0 - maxDist)) {
                        var_s2 = 0x4C8;
                    } else
                    if ((var_s0 + maxDist) < zPos) {
                        var_s2 = 0x488;
                    } else {
                        var_s2 = 0xC0;
                    }
                } else {
                    var_s2 = ((atan2_deg_s16(var_s1 - xPos, var_s0 - zPos) << 8) / 360) + 1000;
                }
            }
        } else if ((xPos < var_s1) && (var_s0 < zPos)) {
            var_t1 = var_t1 + 0x280;
            var_t2 = var_t2 - 0x280;
            yRotation2 = (atan2_deg_s16(var_t2, var_t1) << 8) / 360;
            if (var_s5 <= 0xA) {
                var_s5 = 0xA;
            }
        } else {
            var_s2 = 0x4C8;
        }
        break;

    case 7:
case_7:
        if ((yRotation2 >= 0x40) && (((yRotation2 < 0xC0)))) {
            if ((ABS(xPos - var_s1) < maxDist) && (ABS(zPos - var_s0) < maxDist)) {
                var_s5 = -1;
            } else {
                var_s2 = ((atan2_deg_s16(var_s1 - xPos, (var_s0 - zPos)) << 8) / 360) + 1000;
            }
        } else {
            var_s2 = ((atan2_deg_s16(var_s1 - xPos, (var_s0 + (sp86 >> 1)) - zPos) << 8) / 360) + 1000;
        }
        break;

    case 8:

        if ((func_80305A70_717120(var_s1, var_s0, D_803D5530->position.yPos.w, sp86, 2) != 0) ||
            (func_80305A70_717120(var_s1, var_s0, D_803D5530->position.yPos.w, sp86, 1) != 0)) {
            if ((yRotation2 < 0x60) || (yRotation2 >= 0xA0)) {
                goto case_12;
            } else {
                goto case_11;
            }
        } else {
            if ((zPos < var_s0) || ((yRotation2 >= 0x40) && (yRotation2 < 0xC0))) {
                var_t1 = var_t1 - 0x280;
                yRotation2 = ((atan2_deg_s16(var_t2, var_t1) << 8) / 360);
                if (var_s5 <= 0xA) {
                    var_s5 = 0xA;
                }
            } else {
                var_s2 = 0x468;
            }
        }
        break;

    case 9:
        if (func_80305A70_717120(var_s1, var_s0, D_803D5530->position.yPos.w, sp86, 1) != 0) {
            if (((ABS(xPos - var_s1) < maxDist) && (ABS(zPos - var_s0) < maxDist))) {
                if ((yRotation2 < 0x60) || (yRotation2 >= 0xE0)) {
                    var_s2 = 0x40;
                } else {
                    var_s2 = 0x80;
                }
            } else {
                if (((((xPos - var_s1) + (sp86 >> 1) + zPos) - var_s0) + (sp86 >> 1)) >= sp84) {
                    if ((yRotation2 < 0x60) || (yRotation2 >= 0xE0)) {
                        if (zPos < (var_s0 - maxDist)) {
                            var_s2 = 0x408;
                        } else {
                            if ((var_s0 + maxDist) < zPos) {
                                var_s2 = 0x448;
                            } else {
                                var_s2 = 0x40;
                            }
                        }
                    } else {
                        var_s2 = ((atan2_deg_s16(var_s1 - xPos, var_s0 - zPos) << 8) / 360) + 1000;
                    }
                } else if ((yRotation2 >= 0x60) && (yRotation2 < 0xE0)) {
                    if (xPos < (var_s1 - maxDist)) {
                        var_s2 = 0x448;
                    } else
                    if ((var_s1 + maxDist) < xPos) {
                        var_s2 = 0x488;
                    } else {
                        var_s2 = 0x80;
                    }
                } else {
                    var_s2 = ((atan2_deg_s16(var_s1 - xPos, var_s0 - zPos) << 8) / 360) + 1000;
                }
            }
        } else if ((var_s1 < xPos) && (zPos < var_s0)) {
            var_t1 = (var_t1 - 0x280);
            var_t2 = var_t2 + 0x280;
            yRotation2 = (atan2_deg_s16(var_t2, var_t1) << 8) / 360;
            if (var_s5 <= 0xA) {
                var_s5 = 0xA;
            }
        } else {
            var_s2 = 0x448;
        }
        break;

    case 10:
        if (func_80305A70_717120(var_s1, var_s0, D_803D5530->position.yPos.w, sp86, 2) != 0) {
            if ((ABS(xPos - var_s1) < maxDist) && (ABS(zPos - var_s0) < maxDist)) {
                if ((yRotation2 < 0x20) || (yRotation2 >= 0xA0)) {
                    var_s2 = 0xC0;
                } else {
                    var_s2 = 0x80;
                }
            } else {
                if ((((sp84 - (xPos - var_s1)) - (sp86 >> 1)) + (zPos - var_s0) + (sp86 >> 1)) >= sp84) {
                    if ((yRotation2 < 0x20) || (yRotation2 >= 0xA0)) {
                        if (zPos < (var_s0 - maxDist)) {
                            var_s2 = 0x4C8;
                        } else {
                            if ((var_s0 + maxDist) < zPos) {
                                var_s2 = 0x488;
                            } else {
                                var_s2 = 0xC0;
                            }
                        }
                    } else {
                        var_s2 = ((atan2_deg_s16(var_s1 - xPos, var_s0 - zPos) << 8) / 360) + 1000;
                    }
                } else if ((yRotation2 >= 0x20) && (yRotation2 < 0xA0)) {
                    if (xPos < (var_s1 - maxDist)) {
                        var_s2 = 0x448;
                    } else {
                        if ((var_s1 + maxDist) < xPos) {
                            var_s2 = 0x488;
                        } else {
                            var_s2 = 0x80;
                        }
                    }
                } else {
                    var_s2 = ((atan2_deg_s16(var_s1 - xPos, var_s0 - zPos) << 8) / 360) + 1000;
                }
            }
        } else if ((xPos < var_s1) && (zPos < var_s0)) {
            var_t1 = var_t1 - 0x280;
            var_t2 = var_t2 - 0x280;
            yRotation2 = (atan2_deg_s16(var_t2, var_t1) << 8) / 360;
            if (var_s5 <= 0xA) {
                var_s5 = 0xA;
            }
        } else {
            var_s2 = 0x488;
        }
        break;

    case 11:
case_11:
        if ((yRotation2 < 0x40) || (yRotation2 >= 0xC0)) {
            if ((ABS(xPos - var_s1) < maxDist) && (ABS(zPos - var_s0) < maxDist)) {
                var_s5 = -1;
            } else {
                var_s2 = ((atan2_deg_s16(var_s1 - xPos, var_s0 - zPos) << 8) / 360) + 1000;
            }
        } else {
            var_s2 = ((atan2_deg_s16(var_s1 - xPos, (var_s0 - (sp86 >> 1)) - zPos) << 8) / 360) + 1000;
        }
        break;

    case 12:
case_12:
        if (yRotation2 < 0x80) {
            if (zPos < (var_s0 - maxDist)) {
                var_s2 = 0x408;
            } else if ((var_s0 + maxDist) < zPos) {
                var_s2 = 0x448;
            } else {
                var_s2 = 0x40;
            }
        } else if (zPos < (var_s0 - maxDist)) {
            var_s2 = 0x4C8;
        } else if ((var_s0 + maxDist) < zPos) {
            var_s2 = 0x488;
        } else {
            var_s2 = 0xC0;
        }
        break;

    case 13:
case_13:
        if (yRotation2 >= 0x80) {
            if ((ABS(xPos - var_s1) < maxDist) && (ABS(zPos - var_s0) < maxDist)) {
                    var_s5 = -1;
            } else {
                var_s2 = ((atan2_deg_s16(var_s1 - xPos, var_s0 - zPos) << 8) / 360) + 1000;
            }
        } else {
            var_s2 = ((atan2_deg_s16((var_s1 + (sp86 >> 1)) - xPos, var_s0 - zPos) << 8) / 360) + 1000;
        }
        break;

case_14:
    case 14:
        if (yRotation2 < 0x80) {
            if ((ABS(xPos - var_s1) < maxDist) && (ABS(zPos - var_s0) < maxDist)) {
                var_s5 = -1;
            } else {
                var_s2 = ((atan2_deg_s16(var_s1 - xPos, var_s0 - zPos) << 8) / 360) + 1000;
            }
        } else {
            var_s2 = ((atan2_deg_s16((var_s1 - (sp86 >> 1)) - xPos, var_s0 - zPos) << 8) / 360) + 1000;
        }
        break;
    case 15:
        if ((ABS(xPos - var_s1) < maxDist) && (ABS(zPos - var_s0) < maxDist)) {
            var_s5 = -1;
        } else {
            var_s2 = ((atan2_deg_s16(var_s1 - xPos, var_s0 - zPos) << 8) / 360) + 1000;
        }
        break;
    default:
        break;
    }

    if ((var_s2 >= 0) && (var_s5 > 0)) {
        if (var_s2 >= 1000) {
            var_s2 -= 1000;
            if (var_s5 <= 0xA) {
                var_s5 = 0xA;
            }
        }
        if (func_803051F0_7168A0(D_803D5530->yRotation, var_s2) >= 6) {
            var_s5 = -1;
        }
        yRotation2 = var_s2;
    }

    if (gAnimalState.animals[gCurrentAnimalIndex].unk0->animalType == MOUSE2) {
        curDiff = ABS(gAnimalState.animals[gCurrentAnimalIndex].animal->position.xPos.h - D_803D5530->position.xPos.h);
        if (curDiff < 0x280) {
            minDist = curDiff;
            curDiff = ABS(gAnimalState.animals[gCurrentAnimalIndex].animal->position.zPos.h - D_803D5530->position.zPos.h);
            if (curDiff < 0x280) {
                if (curDiff >= minDist) {
                    minDist = curDiff;
                }
                curDiff = ABS(gAnimalState.animals[gCurrentAnimalIndex].animal->position.yPos.h - D_803D5530->position.yPos.h);
                if (curDiff < 0x280) {

                    if (curDiff >= minDist) {
                        minDist = curDiff;
                    }
                    delta = 128 - ((minDist * 128) / 640);
                    if (D_803D5540 & 0x40) {
                        yRotation2 += delta;
                    } else {
                        yRotation2 -= delta;
                    }
                }
            }
        }
    }

    yRotation2 += (((D_803D5528->unk348 >> 2) * (SIN(D_803D5540 << 2) >> 7)) >> 0xA);
    yRotation = D_803D5530->yRotation;
    var_a0 = (D_803D5530->yRotation - yRotation2) & 0xFF;

    if (var_a0 != 0) {
        defaultYRotation = D_803A47F4_7B5EA4[D_803D5524->animalType];
        if (var_a0 >= 128) {
            var_a0 = 256 - var_a0;
            if (var_a0 < defaultYRotation) {
                yRotation = yRotation + var_a0;
            } else {
                yRotation = yRotation + defaultYRotation;
            }
        } else {
            if (var_a0 < defaultYRotation) {
                yRotation = yRotation - var_a0;
            } else {
                yRotation = yRotation - defaultYRotation;
            }
        }
    }

    yRotation = yRotation & 0xFF;
    if (var_s5 > 0) {
        if (D_803D552C->aiFlags & (AI_FLAG_TURN_DAMPING | AI_FLAG_STRONG_TURN_DAMPING)) {
            var_v0_5 = 7;
            if (D_803D552C->aiFlags & AI_FLAG_TURN_DAMPING) {
                var_v0_5 = 6;
            }
            if (D_803D552C->aiFlags & AI_FLAG_STRONG_TURN_DAMPING) {
                var_v0_5 -= 1;
            }
            var_s5 -= (var_s5 * var_a0) >> var_v0_5;
            if (var_s5 <= 0) {
                var_s5 = -1;
            }
        }
    }

    if ((var_s5 > 0) && (var_s5 < 4)) {
        var_s5 = 4;
    }
    func_802AB8EC_6BCF9C(yRotation, var_s5, yOffset);
}

// ESA: func_8007BD9C
s32 func_80309798_71AE48(Animal *arg0) {
    u8 i, j;
    Animal *tmp;

    tmp = arg0;
    if (tmp->unk4A == 0) {
        if ((tmp->unk16C->objectType != (OB_TYPE_ANIMAL_OFFSET+EVO_TRANSFER)) &&
            (tmp->unk16C->objectType != (OB_TYPE_ANIMAL_OFFSET+EVO)) &&
            (tmp->unk16C->objectType != (OB_TYPE_ANIMAL_OFFSET+EVO_MICROCHIP))) {
            if ((tmp->movementMode != MOVEMENT_MODE_DEACTIVATED) && (tmp->movementMode != MOVEMENT_MODE_2)) {
                if (D_803D5530->unk18C.length == 0) {
                    return 1;
                }
                for (i = 0; i < D_803D5530->unk18C.length; i++) {
                    for (j = 0; j < tmp->unk192.length; j++) {
                        if (D_803D5530->unk18C.unk1[i] == tmp->unk192.unk1[j]) {
                            return 1;
                        }
                    }
                }
            }
        }
    }
    return 0;
}

// ESA: func_8007BE84
s32 func_80309868_71AF18(void) {
    if ((D_803D552C->aiFlags & AI_FLAG_CAN_ATTACK) != 0) {
        if ((D_803E4BE0.unk58 != 0) && (D_803E4BE0.unk54 < D_803A4638_7B5CE8[D_803D5530->unk16C->objectType])) {
            return func_80309798_71AE48(D_803E4BE0.unk58);
        }
    }
    return 0;
}

// ESA: func_8007BF20
s32 func_803098F0_71AFA0(void) {
    s32 xDist = ABS(D_803D5530->position.xPos.h - gAnimalState.animals[gCurrentAnimalIndex].animal->position.xPos.h);
    s32 zDist = ABS(D_803D5530->position.zPos.h - gAnimalState.animals[gCurrentAnimalIndex].animal->position.zPos.h);

    if ((D_803D552C->aiFlags & AI_FLAG_CAN_ATTACK)) {
        if ((s16) (zDist + xDist) < D_803A4638_7B5CE8[D_803D5530->unk16C->objectType]) {
            return func_80309798_71AE48(gAnimalState.animals[gCurrentAnimalIndex].animal);
        }
    }
    return 0;
}

// ESA: func_8007C038
s32 func_803099BC_71B06C(void) {
    if (D_803D552C->waypointMode == WAYPOINT_MODE_ENGAGE_PLAYER) {
        if (D_803D552C->aiFlags & AI_FLAG_CAN_ATTACK) {
            if (D_803D552C->aiTarget != 0) {
                if ((D_803D5524->animalType != EVO_TRANSFER) &&
                    (D_803D5524->animalType != EVO) &&
                    (D_803D5524->animalType != EVO_MICROCHIP)) {
                    if ((D_803D552C->aiTarget->movementMode != MOVEMENT_MODE_DEACTIVATED) && (D_803D552C->aiTarget->movementMode != MOVEMENT_MODE_2)) {
                        return 1;
                    }
                }
            }
        }
        return 0;
    }
    if (D_803D552C->aiFlags & AI_FLAG_CAN_ATTACK) {
        if ((D_803D552C->aiTarget != 0) &&
            (D_803D552C->aiTarget->unk16C->objectType != (OB_TYPE_ANIMAL_OFFSET+SNEAKY_CHAMELEON)) &&
            (D_803D552C->targetDistance < D_803A4638_7B5CE8[D_803D5530->unk16C->objectType])) {
            return func_80309798_71AE48(D_803D552C->aiTarget);
        }
    }
    return 0;
}

// ESA: func_8007C164
s32 func_80309ACC_71B17C(void) {
    if (D_803E4BE0.unk64 != 0) {
        if ((D_803E4BE0.unk60 != NULL) && ((D_803D552C->aiFlags & AI_FLAG_HERD_OR_FOLLOW) != 0) && (D_803E4BE0.distance < 0x280)) {
            return func_80309798_71AE48(D_803E4BE0.unk60);
        }
    }
    return 0;
}

// ESA: func_8007C1E0
s32 func_80309B40_71B1F0(void) {
    if ((D_803D552C->aiFlags & AI_FLAG_HERD_OR_FOLLOW) != 0) {
        if ((D_803D552C->unk280 != NULL) && (D_803D552C->unk284 < 640)) {
            return func_80309798_71AE48(D_803D552C->unk280);
        }
    }
    return 0;
}

s32 unused_func_80309BA0_71B250(void) {
    s32 phi_v1;
    s32 phi_a3;
    s32 phi_v0;
    Animal *a;
    Animal *a2;

    if ((D_803D552C->aiFlags & AI_FLAG_CAN_ATTACK)) {
        a = D_803E4BE0.unk58;
        if (a != NULL) {
            a2 = a;
            phi_a3 = ABS(D_803D552C->unk280->position.xPos.h - a2->position.xPos.h);
            phi_v1 = ABS(D_803D552C->unk280->position.zPos.h - a2->position.zPos.h);

            // typo? function looks completely different without the double assignment
            phi_a3 = ABS(D_803D552C->unk280->position.xPos.h - a2->position.xPos.h);
#if __sgi
            if ((D_803D552C->unk280 && D_803D552C->unk280) && D_803D552C->unk280) {}; // fakematch/regalloc fix
#endif
            phi_v1 = ABS(D_803D552C->unk280->position.zPos.h - a2->position.zPos.h);

            phi_v0 = (phi_v1 + phi_a3) - (D_803D552C->unk280->unk30 + a2->unk30);
            phi_v0 = MAX(1, phi_v0);

            if ((phi_v0 < 320) && (D_803E4BE0.unk54 < D_803A4638_7B5CE8[D_803D5530->unk16C->objectType])) {
                return func_80309798_71AE48(a2);
            }
        }
    }
    return 0;
}

// ESA: func_8007C240
void func_80309C8C_71B33C(void) {
    static s8 D_803A5580_7B6C30 = 0; // .data

    if (D_803D552C->unk270 != 0) {
        D_803D552C->unk287 = 0;
    }
    switch (D_803D552C->unk287) {
    case 0:
        break;
    case 1:
        if ((D_803D552C->unk28A != 0) || (D_803E4BE0.distance < 640)) {
            D_803D552C->unk287 = 0;
            set_nav_state_idle(D_803D5530);
            break;
        }
        D_803D552C->unk288--;
        if (D_803D552C->unk288 <= 0) {
            // do "sheep follow leader" every 4 iterations
            if ((D_803A5580_7B6C30++ & 3) == 0) {
                sheep_follow_leader();
            }
            D_803D552C->unk287 = 2;
            D_803D552C->unk288 = 0;
        }
        break;
    case 2:
        if ((D_803D552C->unk28A != 0) || (++D_803D552C->unk288 >= 70)) {
            D_803D552C->unk287 = 0;
            set_nav_state_idle(D_803D5530);
        }
        break;
    }
}

// functionally similar to func_802F8918_709FC8
// ESA: func_8007C398
s32 func_80309DC4_71B474(void) {
    s16 i, j;

    if (D_803D5530->unk18C.length == 0) {
        return 1;
    }
    for (i = 0; i < D_803D5530->unk18C.length; i++) {
        for (j = 0; j < D_803D5530->unk192.length; j++) {
            if (D_803D5530->unk192.unk1[j] == D_803D5530->unk18C.unk1[i]) {
                return 1;
            }
        }
    }

    return 0;
}

// ESA: func_8007C444
void func_80309E4C_71B4FC(Animal *arg0) {
    D_803D552C->unk2B8 = 0;
    D_803D552C->unk2BC = 0;
    D_803D552C->unk2C0 = 0;
    D_803D552C->unk2B4.state = 0;
    D_803D552C->savedAiFlags = D_803D552C->aiFlags;

    D_803D552C->aiTarget = arg0;
    if (arg0 == gAnimalState.animals[gCurrentAnimalIndex].animal) {
        D_803D552C->unk2B4.unk7 = 1;
    } else {
        D_803D552C->unk2B4.unk7 = 0;
    }
}

// ESA: func_8007C4B0
void func_80309EDC_71B58C(Animal *arg0) {
    D_803D552C->aiTarget = arg0;
    if (arg0 == gAnimalState.animals[gCurrentAnimalIndex].animal) {
        D_803D552C->unk2B4.unk7 = 1;
    } else {
        D_803D552C->unk2B4.unk7 = 0;
    }
}

void func_80309F38_71B5E8(void) {
    LevelRegion *tmp;
#ifdef PROFILE_DEMO
    u32 navStart = profile_demo_detail_begin();
    u32 scanStart;
    u32 distanceStart;
    u32 stateStart;
    u32 animal;
    u32 state;
#endif

    if (D_803D552C->unk2C4 > 0) {
        D_803D552C->unk2C4--;
    }

    get_level_regions_at_point(
        D_803D5530->position.xPos.h >> 6,
        D_803D5530->position.zPos.h >> 6,
        D_803D5530->position.yPos.h >> 6,
        D_803D5530->unk192.unk1,
        &D_803D5530->unk192.length,
        D_803D5530->unk160);

    D_803D5530->unk192.unk1[4] = func_80309DC4_71B474();

    if (D_803D552C->unk270 != 2) {
        if (D_803D5530->unk192.unk1[4] == 0) {
            tmp = &gLevelRegions[D_803D5530->unk18C.unk1[4]];
            set_nav_state_goto_point(
                D_803D5530,
                (tmp->maxTileX + tmp->minTileX) << 5,
                (tmp->maxTileZ + tmp->minTileZ) << 5,
                -1,
                16,
                32);
            D_803D552C->unk270 = 2;
            D_803D552C->aiTarget = 0;
        } else {
            D_803D5530->unk18C.unk1[4] = D_803D5530->unk192.unk1[0];
        }
    }
#ifdef PROFILE_DEMO
    scanStart = profile_demo_detail_begin();
#endif
    func_80305368_716A18(&D_803E4BE0);
#ifdef PROFILE_DEMO
    distanceStart = profile_demo_detail_begin();
#endif

    if (D_803D552C->aiTarget != NULL) {
        D_803D552C->targetDistance = sqrtf(
            ((D_803D552C->aiTarget->position.xPos.h - D_803D5530->position.xPos.h) * (D_803D552C->aiTarget->position.xPos.h - D_803D5530->position.xPos.h)) +
            ((D_803D552C->aiTarget->position.zPos.h - D_803D5530->position.zPos.h) * (D_803D552C->aiTarget->position.zPos.h - D_803D5530->position.zPos.h)));
        D_803D552C->targetDistance = ((D_803D552C->targetDistance - D_803D5524->radius) - D_803D552C->aiTarget->unk30);
        if (D_803D552C->targetDistance < 0) {
            D_803D552C->targetDistance = 1;
        }
    }

    if (D_803D552C->unk280 != NULL) {
        D_803D552C->unk284 = sqrtf(
            ((D_803D552C->unk280->position.xPos.h - D_803D5530->position.xPos.h) * (D_803D552C->unk280->position.xPos.h - D_803D5530->position.xPos.h)) +
            ((D_803D552C->unk280->position.zPos.h - D_803D5530->position.zPos.h) * (D_803D552C->unk280->position.zPos.h - D_803D5530->position.zPos.h)));
        D_803D552C->unk284 = ((D_803D552C->unk284 - D_803D5524->radius) - D_803D552C->unk280->unk30);
        if (D_803D552C->unk284 < 0) {
            D_803D552C->unk284 = 1;
        }
    }

#ifdef PROFILE_DEMO
    animal = D_803D553C;
    state = D_803D552C->unk270;
    stateStart = profile_demo_detail_begin();
#endif
    switch (D_803D552C->unk270) {
    case 0:
        if (D_803D552C->waypointMode != WAYPOINT_MODE_ENGAGE_PLAYER) {
            if (func_80309868_71AF18() != 0) {
                func_80309E4C_71B4FC(D_803E4BE0.unk58);
                D_803D552C->unk270 = 1;
                break;
            }
            if (func_80309ACC_71B17C() != 0) {
                D_803D552C->unk280 = D_803E4BE0.unk60;
                D_803D552C->unk270 = 3;
                break;
            }
            if (D_803D552C->unk2EB != 0) {
                D_803D552C->unk271 += D_803D552C->unk2EB;
                D_803D552C->unk2EB = 0;
                if ((D_803D552C->unk271 >= 3) && (func_803098F0_71AFA0() != 0)) {
                    func_80309E4C_71B4FC(gAnimalState.animals[gCurrentAnimalIndex].animal);
                    D_803D552C->unk270 = 1;
                    D_803D552C->unk271 = 2;
                    break;
                }
                if ((D_803D552C->aiFlags & AI_FLAG_SCRIPTED_PLAYER_ENGAGEMENT) != 0) {
                    D_803D552C->unk2B4.state = 0;
                    D_803D552C->unk270 = 6;
                    break;
                }
            }
        }

        if (D_803D5530->commands.unk1A8 != NULL) {
            run_entity_script((Entity*)D_803D5530);
        }
        func_80309C8C_71B33C();
        func_80362CC4_774374(D_803D5530);
        func_803633C4_774A74(D_803D5530);
        func_803071BC_71886C();
        break;
    case 1:
        if (func_803099BC_71B06C() != 0) {
            if ((D_803D552C->waypointMode != WAYPOINT_MODE_ENGAGE_PLAYER) &&
                (D_803E4BE0.unk58 != D_803D552C->aiTarget) &&
                (func_80309868_71AF18() != 0)) {
                func_80309EDC_71B58C(D_803E4BE0.unk58);
            }
        } else {
            D_803D552C->unk270 = 0;
            D_803D552C->aiFlags = D_803D552C->savedAiFlags;
            D_803D552C->unk2B4.unk4 = 0;
            D_803D552C->aiTarget = 0;
            D_803D552C->unk287 = 0;

            if (D_803D552C->unk271 > 2) {
                D_803D552C->unk271 = 0;
            }
            func_80363FF0_7756A0(D_803D5530);
            break;
        }

        func_80389764_79AE14(0);
        func_803633C4_774A74(D_803D5530);
        func_803071BC_71886C();
        break;
    case 2:
        if (D_803D5530->unk192.unk1[4] != 0) {
            func_80363FF0_7756A0(D_803D5530);
            D_803D552C->unk270 = 0;
            D_803D552C->unk287 = 0;
        }

        func_803633C4_774A74(D_803D5530);
        func_803071BC_71886C();
        break;
    case 3:
        if (func_80309B40_71B1F0() == 0) {
            func_80363FF0_7756A0(D_803D5530);
            D_803D552C->unk270 = 0;
            D_803D552C->unk280 = NULL;
            D_803D552C->unk287 = 0;
            break;
        }
        if ((D_803E4BE0.unk60 != D_803D552C->unk280) && (D_803E4BE0.unk64 != 0)) {
            D_803D552C->unk280 = D_803E4BE0.unk60;
            break;
        }
        if ((D_803D552C->unk280->unk2B4.unk4 != 0) && (D_803D552C->unk284 < 480)) {
            func_80309E4C_71B4FC(D_803D552C->unk280->aiTarget);
            D_803D552C->unk270 = 4;
        }
        func_803633C4_774A74(D_803D5530);
        func_803071BC_71886C();
        D_803D552C->unk280->unk2B4.unk8++;
        break;
    case 4:
        if (func_80309B40_71B1F0() == 0) {
            D_803D552C->unk270 = 0;
            D_803D552C->aiFlags = D_803D552C->savedAiFlags;
            D_803D552C->aiTarget = 0;
            D_803D552C->unk280 = NULL;
            D_803D552C->unk287 = 0;
            func_80363FF0_7756A0(D_803D5530);
            break;
        }

        D_803D552C->unk280->unk2B4.unk8++;

        if ((D_803D552C->unk284 > 490) || (D_803D552C->unk280->aiTarget == 0) || (D_803D552C->unk280->unk2B4.unk4 == 0)) {
            D_803D552C->unk270 = 3;
            D_803D552C->aiFlags = D_803D552C->savedAiFlags;
            D_803D552C->aiTarget = 0;
            set_nav_state_idle(D_803D5530);
            break;
        }

        func_80389764_79AE14(1);
        func_803633C4_774A74(D_803D5530);
        func_803071BC_71886C();

        break;
    case 5:
        if (func_80309B40_71B1F0() == 0) {
            D_803D552C->unk270 = 0;
            D_803D552C->aiFlags = D_803D552C->savedAiFlags;
            D_803D552C->aiTarget = 0;
            D_803D552C->unk280 = NULL;
            D_803D552C->unk287 = 0;
            func_80363FF0_7756A0(D_803D5530);
            break;
        }

        D_803D552C->unk280->unk2B4.unk8++;

        if ((D_803D552C->unk280->targetDistance > 320) ||
            (D_803E4BE0.distance > 490) ||
            (func_80362B00_7741B0(D_803D552C->aiTarget))) {
            D_803D552C->unk270 = 3;
            D_803D552C->aiFlags = D_803D552C->savedAiFlags;
            D_803D552C->aiTarget = 0;
            set_nav_state_idle(D_803D5530);
            break;
        }

        func_80389764_79AE14(2);
        func_803633C4_774A74(D_803D5530);
        func_803071BC_71886C();
        break;
    case 6:
        if ((D_803D552C->aiFlags & AI_FLAG_SCRIPTED_PLAYER_ENGAGEMENT) == 0) {
            func_80363FF0_7756A0(D_803D5530);
            D_803D552C->unk270 = 0;
            D_803D552C->unk2EB = 0;
            D_803D552C->unk287 = 0;
        } else if (func_803897B0_79AE60(D_803D552C->unk271) != 0) {
            func_80363FF0_7756A0(D_803D5530);
            D_803D552C->unk270 = 0;
            D_803D552C->unk287 = 0;
        } else if (D_803D552C->unk2EB != 0) {
            D_803D552C->unk271 += D_803D552C->unk2EB;
            D_803D552C->unk2EB = 0;
            if (D_803D552C->unk271 >= 3) {
                func_80309E4C_71B4FC(gAnimalState.animals[gCurrentAnimalIndex].animal);
                D_803D552C->unk270 = 1;
                D_803D552C->unk271 = 2;
            }
        }
        func_803633C4_774A74(D_803D5530);
        func_803071BC_71886C();
        break;
    }

    D_803D552C->unk2B4.unk8 = 0;
#ifdef PROFILE_DEMO
    profile_demo_nav_phases(scanStart - navStart, distanceStart - scanStart,
                            stateStart - distanceStart, profile_demo_detail_begin() - stateStart,
                            animal, state);
#endif
}

// ESA: func_8007CE7C
void func_8030A8EC_71BF9C(void) {
    Animal *animal = gAnimalState.animals[gCurrentAnimalIndex].animal;
    get_level_regions_at_point(animal->position.xPos.h >> 6, animal->position.zPos.h >> 6, animal->position.yPos.h >> 6,
                         animal->unk192.unk1, &animal->unk192.length, animal->unk160);
}

void animal_jump(void) {
    if ((D_803D5524->jumpFlags & 1) && (D_803D5524->class == CLASS_WALK)) {
        if ((D_803D5530->movementState == MOVEMENT_STATE_GROUND) || (D_803D5530->movementState == MOVEMENT_STATE_FLYING)) {
            switch (D_803D5530->state) {
            case STATE_STANDING:
                func_802A6390_6B7A40();
                break;
            case STATE_WALKING:
                func_802A6390_6B7A40();
                break;
            case STATE_RUNNING:
                func_802A63C0_6B7A70();
                break;
            default:
                break;
            }
        }
    }
}

// ESA: func_8007CFAC
s32 func_8030AA08_71C0B8(Animal *arg0, Animal *arg1) {
    if (arg0 == arg1->aiTarget) {
        return 0;
    }
    if ((arg1->aiFlags & AI_FLAG_CAN_ATTACK) || (arg1->aiFlags & AI_FLAG_CAN_FLEE)) {
        s16 ai_behavior = get_ai_behaviour(arg1->unk16C->objectType, arg0->unk16C->objectType);
        if ((ai_behavior == AI_ATTACK) || (ai_behavior == AI_FLEE))
            return 0;
    }
    return 1;
}
