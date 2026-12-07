package main

import (
	"bytes"
	"crypto/sha256"
	"fmt"
	"os"
	"strconv"
	"time"
)

func load(path string) []byte {
	value, err := os.ReadFile(path)
	if err != nil {
		panic(err)
	}
	return value
}

func main() {
	path := "fixtures/" + os.Args[1]
	data, want := load(path+".bin"), load(path+".sha")
	rounds, err := strconv.Atoi(os.Args[2])
	if err != nil {
		panic(err)
	}
	digest := sha256.Sum256(data)
	if !bytes.Equal(digest[:], want) {
		panic("incorrect SHA-256 digest")
	}
	start := time.Now()
	for i := 0; i < rounds; i++ {
		digest = sha256.Sum256(data)
	}
	elapsed := time.Since(start)
	if !bytes.Equal(digest[:], want) {
		panic("incorrect SHA-256 digest")
	}
	fmt.Println(elapsed.Nanoseconds())
}
