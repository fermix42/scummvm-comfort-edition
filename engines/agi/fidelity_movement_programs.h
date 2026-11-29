// SPDX-License-Identifier: GPL-3.0-or-later
// Fixed synthetic VM inputs; no arbitrary script upload interface.
#ifndef AGI_FIDELITY_MOVEMENT_PROGRAMS_H
#define AGI_FIDELITY_MOVEMENT_PROGRAMS_H

static const byte movementProgram0[] = {1, 20, 4, 30, 7, 4, 31, 8, 0};
static const byte movementProgram1[] = {1, 20, 4, 30, 7, 4, 31, 8, 255, 1, 20, 1, 255, 4, 0, 24, 1, 40, 100, 255, 1, 20, 3, 255, 10, 0, 3, 21, 253, 3, 22, 1, 39, 1, 21, 22, 0};
static const byte movementProgram2[] = {1, 20, 4, 30, 7, 4, 31, 8, 255, 1, 20, 1, 255, 3, 0, 29, 1, 40, 255, 1, 20, 3, 255, 2, 0, 38, 1, 255, 1, 20, 5, 255, 3, 0, 30, 1, 42, 0};
static const byte movementProgram3[] = {1, 20, 4, 30, 7, 4, 31, 8, 255, 1, 20, 1, 255, 1, 0, 46, 255, 1, 20, 6, 255, 1, 0, 47, 0};
static const byte movementProgram4[] = {1, 20, 4, 30, 7, 4, 31, 8, 255, 1, 20, 1, 255, 5, 0, 34, 31, 99, 35, 103, 255, 1, 20, 4, 255, 7, 0, 35, 31, 1, 40, 100, 1, 45, 0};
static const byte movementProgram5[] = {1, 20, 4, 30, 7, 4, 31, 8, 255, 1, 20, 1, 255, 6, 0, 31, 0, 84, 100, 1, 46, 0};
static const byte movementProgram6[] = {1, 20, 4, 30, 7, 4, 31, 8, 255, 1, 20, 1, 255, 7, 0, 50, 254, 0, 0, 80, 100, 0, 255, 1, 20, 4, 255, 7, 0, 50, 254, 1, 1, 32, 100, 14, 0};
static const struct {
	const byte *data;
	uint size;
} movementPrograms[] = {
	{movementProgram0, sizeof(movementProgram0)},
	{movementProgram1, sizeof(movementProgram1)},
	{movementProgram2, sizeof(movementProgram2)},
	{movementProgram3, sizeof(movementProgram3)},
	{movementProgram4, sizeof(movementProgram4)},
	{movementProgram5, sizeof(movementProgram5)},
	{movementProgram6, sizeof(movementProgram6)},
};

#endif // AGI_FIDELITY_MOVEMENT_PROGRAMS_H
