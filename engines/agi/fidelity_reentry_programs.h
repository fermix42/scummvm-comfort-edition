// SPDX-License-Identifier: GPL-3.0-or-later
// Fixed synthetic VM inputs, not caller-supplied scripts.
#ifndef AGI_FIDELITY_REENTRY_PROGRAMS_H
#define AGI_FIDELITY_REENTRY_PROGRAMS_H

static const byte reentryCall[] = {1, 20, 64, 254, 3, 36, 99, 0};
static const byte reentryPersistent[] = {1, 20, 54, 254, 3, 36, 99, 0};
static const byte reentryGlobal[] = {1, 20, 79, 253, 3, 36, 99, 0};
static const byte reentryCallee[] = {1, 21, 4, 31, 9, 4, 34, 7, 4, 35, 8, 4, 32, 13, 3, 33, 0, 255, 11, 0, 255, 3, 0, 3, 33, 1, 0};
static const struct {
	const byte *data;
	uint size;
} reentryPrograms[] = {
	{reentryCall, sizeof(reentryCall)},
	{reentryPersistent, sizeof(reentryPersistent)},
	{reentryGlobal, sizeof(reentryGlobal)}};

#endif // AGI_FIDELITY_REENTRY_PROGRAMS_H
