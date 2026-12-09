package main

import (
	"fmt"
	"os"
	"strconv"
	"time"
)

func number(value string) uint64 {
	parsed, err := strconv.ParseUint(value, 10, 64)
	if err != nil {
		panic(err)
	}
	return parsed
}

func main() {
	rounds := number(os.Args[1])
	expected := number(os.Args[2])
	var checksum uint64
	start := time.Now()
	for iteration := uint64(0); iteration < rounds; iteration++ {
		for _, item := range os.Args[3:] {
			checksum ^= number(item)
		}
	}
	elapsed := time.Since(start)
	if checksum != expected {
		panic("incorrect checksum")
	}
	fmt.Println(elapsed.Nanoseconds())
}
