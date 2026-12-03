package sample_layout

/*
#cgo CFLAGS: -I${SRCDIR}/native/include
#cgo LDFLAGS: -L${SRCDIR}/native/lib -lsample_layout
#include <stddef.h>
#include <stdint.h>
#include "sample_layout.h"

static inline sample_layout_Packet fdn_go_call_0(uint8_t arg0) {
    return sample_layout_make(arg0);
}
enum { fdn_go_size_0 = sizeof(sample_layout_Packet) };
enum { fdn_go_offset_0_0 = offsetof(sample_layout_Packet, Bytes) };
enum { fdn_go_offset_0_1 = offsetof(sample_layout_Packet, Flags) };
enum { fdn_go_offset_0_2 = offsetof(sample_layout_Packet, Weight) };
*/
import "C"

import "unsafe"

type Packet struct {
	Bytes  [3]uint8
	Flags  [2]bool
	Weight float32
}

const _ = uint8(unsafe.Sizeof(Packet{}) - C.fdn_go_size_0)
const _ = uint8(C.fdn_go_size_0 - unsafe.Sizeof(Packet{}))
const _ = uint8(unsafe.Offsetof(Packet{}.Bytes) - C.fdn_go_offset_0_0)
const _ = uint8(C.fdn_go_offset_0_0 - unsafe.Offsetof(Packet{}.Bytes))
const _ = uint8(unsafe.Offsetof(Packet{}.Flags) - C.fdn_go_offset_0_1)
const _ = uint8(C.fdn_go_offset_0_1 - unsafe.Offsetof(Packet{}.Flags))
const _ = uint8(unsafe.Offsetof(Packet{}.Weight) - C.fdn_go_offset_0_2)
const _ = uint8(C.fdn_go_offset_0_2 - unsafe.Offsetof(Packet{}.Weight))

func MakePacket(seed uint8) Packet {
	result := C.fdn_go_call_0(C.uint8_t(seed))
	return *(*Packet)(unsafe.Pointer(&result))
}
