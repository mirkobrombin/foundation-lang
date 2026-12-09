package main

import (
	"bytes"
	"encoding/base64"
	"fmt"
	"os"
	"strconv"
	"time"
)

func load(path string) []byte {
	data, err := os.ReadFile(path)
	if err != nil {
		panic(err)
	}
	return data
}

func decode(input string) []byte {
	data, err := base64.StdEncoding.DecodeString(input)
	if err != nil {
		panic(err)
	}
	return data
}

func main() {
	base := "fixtures/" + os.Args[2]
	raw := load(base + ".bin")
	encoded := string(load(base + ".b64"))
	rounds, err := strconv.Atoi(os.Args[3])
	if err != nil {
		panic(err)
	}
	if os.Args[1] == "encode" {
		result := base64.StdEncoding.EncodeToString(raw)
		if result != encoded {
			panic("incorrect encoding")
		}
		start := time.Now()
		for i := 0; i < rounds; i++ {
			result = base64.StdEncoding.EncodeToString(raw)
		}
		elapsed := time.Since(start)
		if result != encoded {
			panic("incorrect encoding")
		}
		fmt.Println(elapsed.Nanoseconds())
		return
	}
	result := decode(encoded)
	if !bytes.Equal(result, raw) {
		panic("incorrect decoding")
	}
	start := time.Now()
	for i := 0; i < rounds; i++ {
		result = decode(encoded)
	}
	elapsed := time.Since(start)
	if !bytes.Equal(result, raw) {
		panic("incorrect decoding")
	}
	fmt.Println(elapsed.Nanoseconds())
}
