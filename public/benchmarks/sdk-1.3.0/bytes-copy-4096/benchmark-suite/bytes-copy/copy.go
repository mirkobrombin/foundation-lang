package main

import (
	"bytes"
	"fmt"
	"os"
	"strconv"
	"time"
)

//go:noinline
func wipe(data []byte) {
	clear(data)
}

func main() {
	input, err := os.ReadFile("fixtures/" + os.Args[1] + ".bin")
	if err != nil {
		panic(err)
	}
	rounds, err := strconv.Atoi(os.Args[2])
	if err != nil {
		panic(err)
	}
	result := bytes.Clone(input)
	if !bytes.Equal(result, input) {
		panic("incorrect byte copy")
	}
	start := time.Now()
	for i := 0; i < rounds; i++ {
		previous := result
		result = bytes.Clone(input)
		wipe(previous)
	}
	elapsed := time.Since(start)
	if !bytes.Equal(result, input) {
		panic("incorrect byte copy")
	}
	fmt.Println(elapsed.Nanoseconds())
}
