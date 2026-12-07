package main

import (
	"encoding/binary"
	"fmt"
	"os"
	"slices"
	"time"
)

func read(path string) []uint64 {
	raw, err := os.ReadFile(path)
	if err != nil || len(raw) != 800000 {
		panic("read sort fixture")
	}
	values := make([]uint64, len(raw)/8)
	for i := range values {
		values[i] = binary.LittleEndian.Uint64(raw[8*i:])
	}
	return values
}

func main() {
	name := os.Args[1]
	input := read("fixtures/" + name + ".in")
	expected := read("fixtures/" + name + ".out")
	values := make([]uint64, len(input))
	for i := 0; i < 13; i++ {
		copy(values, input)
		start := time.Now()
		slices.Sort(values)
		elapsed := time.Since(start)
		if !slices.Equal(values, expected) {
			panic("incorrectly sorted output")
		}
		fmt.Println(name, elapsed.Nanoseconds())
	}
}
