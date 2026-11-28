/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef AGI_ST10_OBJECTS_H
#define AGI_ST10_OBJECTS_H
#include "common/array.h"
#include "common/stream.h"

namespace Agi {

// Original $86fc active prefix and $8712 retained pointer slots. IDs replace
// host addresses. AI walks the retained tail; collision/drawing use the prefix.
class ST10ObjectRegistry {
    Common::Array<byte> _slots;
    uint16 _active = 0;
    bool _legacy = false;
public:
    enum { kCapacity = 256, kSerializedSize = 265 };
    void clear() { _slots.clear(); _active = 0; _legacy = false; }
    void reset() { clear(); _slots.push_back(0); _active = 1; }
    void legacy() { clear(); _legacy = true; }
    bool isLegacy() const { return _legacy; }
    uint count(bool retained = false) const { return retained ? _slots.size() : _active; }
    byte at(uint i) const { return _slots[i]; }
    bool append(byte id) {
        if (_legacy) return true; // Version12 never recorded this history.
        if (_active >= kCapacity) return false;
        if (_active < _slots.size()) _slots[_active] = id;
        else _slots.push_back(id);
        ++_active;
        return true;
    }
    void newRoom() {
        if (_legacy) return; // Retain explicit compatibility mode until restart.
        if (_slots.empty()) reset();
        else _active = 1; // Original leaves the tail in place.
    }
    bool valid() const {
        return _legacy ? _active == 0 && _slots.empty() :
            !_slots.empty() && _slots[0] == 0 && _active >= 1 && _active <= _slots.size() && _slots.size() <= kCapacity;
    }
    bool write(Common::WriteStream &out) const {
        if (!valid()) return false;
        out.writeUint32BE(MKTAG('S', 'T', 'O', '1'));
        out.writeByte(_legacy ? 1 : 0);
        out.writeUint16BE(_active);
        out.writeUint16BE(_slots.size());
        for (uint i = 0; i < kCapacity; ++i) out.writeByte(i < _slots.size() ? _slots[i] : 0);
        return !out.err();
    }
    bool read(Common::ReadStream &in) {
        ST10ObjectRegistry pending;
        if (in.readUint32BE() != MKTAG('S', 'T', 'O', '1')) return false;
        const byte mode = in.readByte();
        pending._active = in.readUint16BE();
        const uint size = in.readUint16BE();
        if (mode > 1 || size > kCapacity) return false;
        pending._legacy = mode != 0;
        for (uint i = 0; i < kCapacity; ++i) {
            const byte id = in.readByte();
            if (i < size) pending._slots.push_back(id);
            else if (id) return false;
        }
        if (in.err() || in.eos() || !pending.valid()) return false;
        *this = pending; // Malformed extensions never partially replace state.
        return true;
    }
};
} // namespace Agi
#endif
