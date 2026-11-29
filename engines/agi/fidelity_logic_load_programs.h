// SPDX-License-Identifier: GPL-3.0-or-later
// Fixed owned VM inputs; actual supplied resources load through production code.
#ifndef AGI_FIDELITY_LOGIC_LOAD_PROGRAMS_H
#define AGI_FIDELITY_LOGIC_LOAD_PROGRAMS_H

static const byte logicLoadProgram0[] = {54, 0, 3, 30, 1, 0};
static const byte logicLoadProgram1[] = {54, 0, 54, 0, 3, 30, 2, 0};
static const byte logicLoadProgram2[] = {79, 0, 79, 99, 3, 30, 3, 0};
static const byte logicLoadProgram3[] = {54, 99, 79, 0, 54, 99, 3, 30, 4, 0};
static const byte logicLoadProgram4[] = {54, 0, 64, 99, 3, 30, 99, 0};
static const byte logicLoadProgram5[] = {79, 1, 54, 2, 64, 1, 3, 30, 99, 0};
static const byte logicLoadProgram6[] = {54, 1, 54, 2, 54, 1, 3, 30, 6, 0};
static const struct {
	const byte *data;
	uint size;
} logicLoadPrograms[] = {
	{logicLoadProgram0, sizeof(logicLoadProgram0)},
	{logicLoadProgram1, sizeof(logicLoadProgram1)},
	{logicLoadProgram2, sizeof(logicLoadProgram2)},
	{logicLoadProgram3, sizeof(logicLoadProgram3)},
	{logicLoadProgram4, sizeof(logicLoadProgram4)},
	{logicLoadProgram5, sizeof(logicLoadProgram5)},
	{logicLoadProgram6, sizeof(logicLoadProgram6)},
};

#endif // AGI_FIDELITY_LOGIC_LOAD_PROGRAMS_H
