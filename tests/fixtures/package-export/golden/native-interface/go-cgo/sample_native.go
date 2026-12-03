package sample_native

/*
#cgo CFLAGS: -I${SRCDIR}/native/include
#cgo LDFLAGS: -L${SRCDIR}/native/lib -lsample_native -lm
#include <stddef.h>
#include <stdint.h>
#include "sample_native.h"

typedef int32_t (*fdn_go_callback_0)(const sample_native_NativeContext *);
typedef int32_t (*fdn_go_callback_1)(const sample_native_NativeScale *);
typedef int32_t (*fdn_go_callback_2)(int32_t);

static inline int32_t fdn_go_call_0(int32_t arg0) {
    return sample_apply(arg0);
}
static inline int32_t fdn_go_call_1(int32_t arg0) {
    return sample_callback(arg0);
}
static inline int32_t fdn_go_call_2(int32_t arg0) {
    return sample_increment(arg0);
}
static inline int32_t fdn_go_call_3(uintptr_t arg0, int32_t arg1) {
    return sample_invoke((fdn_go_callback_2)arg0, arg1);
}
static inline int32_t fdn_go_call_4(int32_t arg0) {
    return sample_round_trip(arg0);
}
static inline void fdn_go_call_5(const sample_native_NativePoint * arg0, sample_native_NativePoint * arg1, int32_t arg2) {
    sample_shift(arg0, arg1, arg2);
}
static inline double fdn_go_call_6(double arg0) {
    return sample_sine(arg0);
}
enum { fdn_go_size_0 = sizeof(sample_native_NativeContext) };
enum { fdn_go_offset_0_0 = offsetof(sample_native_NativeContext, Value) };
enum { fdn_go_size_1 = sizeof(sample_native_NativeScale) };
enum { fdn_go_offset_1_0 = offsetof(sample_native_NativeScale, Factor) };
enum { fdn_go_size_2 = sizeof(sample_native_NativePoint) };
enum { fdn_go_offset_2_0 = offsetof(sample_native_NativePoint, Context) };
enum { fdn_go_offset_2_1 = offsetof(sample_native_NativePoint, X) };
enum { fdn_go_offset_2_2 = offsetof(sample_native_NativePoint, Y) };
enum { fdn_go_offset_2_3 = offsetof(sample_native_NativePoint, Ready) };
enum { fdn_go_offset_2_4 = offsetof(sample_native_NativePoint, Transform) };
enum { fdn_go_offset_2_5 = offsetof(sample_native_NativePoint, Measure) };
enum { fdn_go_offset_2_6 = offsetof(sample_native_NativePoint, Scale) };
*/
import "C"

import "unsafe"

type Callback0 uintptr
type Callback1 uintptr
type Callback2 uintptr

type NativeContext struct {
	Value int32
}

type NativeScale struct {
	Factor int32
}

type NativePoint struct {
	Context   NativeContext
	X         int32
	Y         int32
	Ready     bool
	Transform Callback2
	Measure   Callback0
	Scale     Callback1
}

const _ = uint8(unsafe.Sizeof(NativeContext{}) - C.fdn_go_size_0)
const _ = uint8(C.fdn_go_size_0 - unsafe.Sizeof(NativeContext{}))
const _ = uint8(unsafe.Offsetof(NativeContext{}.Value) - C.fdn_go_offset_0_0)
const _ = uint8(C.fdn_go_offset_0_0 - unsafe.Offsetof(NativeContext{}.Value))

const _ = uint8(unsafe.Sizeof(NativeScale{}) - C.fdn_go_size_1)
const _ = uint8(C.fdn_go_size_1 - unsafe.Sizeof(NativeScale{}))
const _ = uint8(unsafe.Offsetof(NativeScale{}.Factor) - C.fdn_go_offset_1_0)
const _ = uint8(C.fdn_go_offset_1_0 - unsafe.Offsetof(NativeScale{}.Factor))

const _ = uint8(unsafe.Sizeof(NativePoint{}) - C.fdn_go_size_2)
const _ = uint8(C.fdn_go_size_2 - unsafe.Sizeof(NativePoint{}))
const _ = uint8(unsafe.Offsetof(NativePoint{}.Context) - C.fdn_go_offset_2_0)
const _ = uint8(C.fdn_go_offset_2_0 - unsafe.Offsetof(NativePoint{}.Context))
const _ = uint8(unsafe.Offsetof(NativePoint{}.X) - C.fdn_go_offset_2_1)
const _ = uint8(C.fdn_go_offset_2_1 - unsafe.Offsetof(NativePoint{}.X))
const _ = uint8(unsafe.Offsetof(NativePoint{}.Y) - C.fdn_go_offset_2_2)
const _ = uint8(C.fdn_go_offset_2_2 - unsafe.Offsetof(NativePoint{}.Y))
const _ = uint8(unsafe.Offsetof(NativePoint{}.Ready) - C.fdn_go_offset_2_3)
const _ = uint8(C.fdn_go_offset_2_3 - unsafe.Offsetof(NativePoint{}.Ready))
const _ = uint8(unsafe.Offsetof(NativePoint{}.Transform) - C.fdn_go_offset_2_4)
const _ = uint8(C.fdn_go_offset_2_4 - unsafe.Offsetof(NativePoint{}.Transform))
const _ = uint8(unsafe.Offsetof(NativePoint{}.Measure) - C.fdn_go_offset_2_5)
const _ = uint8(C.fdn_go_offset_2_5 - unsafe.Offsetof(NativePoint{}.Measure))
const _ = uint8(unsafe.Offsetof(NativePoint{}.Scale) - C.fdn_go_offset_2_6)
const _ = uint8(C.fdn_go_offset_2_6 - unsafe.Offsetof(NativePoint{}.Scale))

func FoundationApply(value int32) int32 {
	result := C.fdn_go_call_0(C.int32_t(value))
	return int32(result)
}

func FoundationCallback(value int32) int32 {
	result := C.fdn_go_call_1(C.int32_t(value))
	return int32(result)
}

func FoundationIncrement(value int32) int32 {
	result := C.fdn_go_call_2(C.int32_t(value))
	return int32(result)
}

func FoundationInvoke(callback Callback2, value int32) int32 {
	result := C.fdn_go_call_3(C.uintptr_t(callback), C.int32_t(value))
	return int32(result)
}

func FoundationRoundTrip(value int32) int32 {
	result := C.fdn_go_call_4(C.int32_t(value))
	return int32(result)
}

func FoundationShift(point *NativePoint, shifted *NativePoint, delta int32) {
	C.fdn_go_call_5((*C.sample_native_NativePoint)(unsafe.Pointer(point)), (*C.sample_native_NativePoint)(unsafe.Pointer(shifted)), C.int32_t(delta))
}

func FoundationSine(value float64) float64 {
	result := C.fdn_go_call_6(C.double(value))
	return float64(result)
}
