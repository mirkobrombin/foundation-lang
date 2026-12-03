package sample_native

import (
	"fmt"
	"github.com/ebitengine/purego"
)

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

type Library struct {
	handle uintptr
	call0  func(int32) int32
	call1  func(int32) int32
	call2  func(int32) int32
	call3  func(func(int32) int32, int32) int32
	call4  func(int32) int32
	call5  func(*NativePoint, *NativePoint, int32)
	call6  func(float64) float64
}

func Open(path string) (*Library, error) {
	handle, err := purego.Dlopen(path, purego.RTLD_NOW|purego.RTLD_LOCAL)
	if err != nil {
		return nil, err
	}
	library := &Library{handle: handle}
	if err := bind(&library.call0, handle, "sample_apply"); err != nil {
		_ = purego.Dlclose(handle)
		return nil, err
	}
	if err := bind(&library.call1, handle, "sample_callback"); err != nil {
		_ = purego.Dlclose(handle)
		return nil, err
	}
	if err := bind(&library.call2, handle, "sample_increment"); err != nil {
		_ = purego.Dlclose(handle)
		return nil, err
	}
	if err := bind(&library.call3, handle, "sample_invoke"); err != nil {
		_ = purego.Dlclose(handle)
		return nil, err
	}
	if err := bind(&library.call4, handle, "sample_round_trip"); err != nil {
		_ = purego.Dlclose(handle)
		return nil, err
	}
	if err := bind(&library.call5, handle, "sample_shift"); err != nil {
		_ = purego.Dlclose(handle)
		return nil, err
	}
	if err := bind(&library.call6, handle, "sample_sine"); err != nil {
		_ = purego.Dlclose(handle)
		return nil, err
	}
	return library, nil
}

func bind(target any, handle uintptr, symbol string) error {
	address, err := purego.Dlsym(handle, symbol)
	if err != nil {
		return fmt.Errorf("foundation symbol %s: %w", symbol, err)
	}
	purego.RegisterFunc(target, address)
	return nil
}

func (library *Library) Close() error {
	if library.handle == 0 {
		return nil
	}
	err := purego.Dlclose(library.handle)
	if err == nil {
		library.handle = 0
	}
	return err
}

func (library *Library) requireOpen() {
	if library.handle == 0 {
		panic("foundation library is closed")
	}
}

func (library *Library) FoundationApply(value int32) int32 {
	library.requireOpen()
	return library.call0(value)
}

func (library *Library) FoundationCallback(value int32) int32 {
	library.requireOpen()
	return library.call1(value)
}

func (library *Library) FoundationIncrement(value int32) int32 {
	library.requireOpen()
	return library.call2(value)
}

func (library *Library) FoundationInvoke(callback func(int32) int32, value int32) int32 {
	library.requireOpen()
	return library.call3(callback, value)
}

func (library *Library) FoundationRoundTrip(value int32) int32 {
	library.requireOpen()
	return library.call4(value)
}

func (library *Library) FoundationShift(point *NativePoint, shifted *NativePoint, delta int32) {
	library.requireOpen()
	library.call5(point, shifted, delta)
}

func (library *Library) FoundationSine(value float64) float64 {
	library.requireOpen()
	return library.call6(value)
}
