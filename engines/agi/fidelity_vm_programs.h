// SPDX-License-Identifier: GPL-3.0-or-later
// Fixed complete VM inputs; program7 uses the sparse signed-branch fixture.
#ifndef AGI_FIDELITY_VM_PROGRAMS_H
#define AGI_FIDELITY_VM_PROGRAMS_H

static const byte vmProgram0[] = {4, 30, 20, 1, 30, 2, 30, 5, 30, 255, 7, 30, 1, 0};
static const byte vmProgram1[] = {255, 1, 20, 0, 255, 3, 0, 3, 30, 111, 5, 30, 1, 0};
static const byte vmProgram2[] = {255, 7, 20, 255, 5, 0, 2, 20, 254, 245, 255, 4, 30, 20, 0};
static const byte vmProgram3[] = {255, 252, 1, 20, 0, 253, 2, 20, 21, 252, 255, 10, 0, 255, 3, 21, 250, 255, 3, 0, 3, 30, 222, 1, 31, 0};
static const byte vmProgram4[] = {254, 3, 0, 3, 30, 99, 3, 31, 252, 0};
static const byte vmProgram5[] = {3, 30, 17, 0, 3, 30, 99, 0};
static const byte vmProgram6[] = {82, 3, 30, 42, 82, 1, 30, 0};
static const byte vmProgram7[] = {0};
static const byte vmProgram8[] = {3, 252, 3, 4, 30, 252, 0};
static const byte vmProgram9[] = {3, 250, 0, 4, 30, 250, 0};
static const byte vmProgram10[] = {3, 254, 1, 4, 30, 254, 0};
static const byte vmProgram11[] = {4, 250, 20, 4, 30, 250, 0};
static const byte vmProgram12[] = {4, 252, 20, 4, 30, 252, 0};
static const byte vmProgram13[] = {4, 254, 20, 4, 30, 254, 0};
static const struct {
	const byte *data;
	uint size;
} vmPrograms[] = {
	{vmProgram0, sizeof(vmProgram0)},
	{vmProgram1, sizeof(vmProgram1)},
	{vmProgram2, sizeof(vmProgram2)},
	{vmProgram3, sizeof(vmProgram3)},
	{vmProgram4, sizeof(vmProgram4)},
	{vmProgram5, sizeof(vmProgram5)},
	{vmProgram6, sizeof(vmProgram6)},
	{vmProgram7, sizeof(vmProgram7)},
	{vmProgram8, sizeof(vmProgram8)},
	{vmProgram9, sizeof(vmProgram9)},
	{vmProgram10, sizeof(vmProgram10)},
	{vmProgram11, sizeof(vmProgram11)},
	{vmProgram12, sizeof(vmProgram12)},
	{vmProgram13, sizeof(vmProgram13)},
};

#endif // AGI_FIDELITY_VM_PROGRAMS_H
