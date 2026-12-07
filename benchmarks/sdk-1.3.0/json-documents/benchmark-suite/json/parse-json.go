package main

import (
	"bytes"
	"encoding/json"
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

func score(value any) int {
	switch node := value.(type) {
	case nil:
		return 1
	case bool:
		if node {
			return 13
		}
		return 7
	case json.Number:
		return len(node)
	case string:
		return len(node)
	case []any:
		total := 0
		for _, item := range node {
			total += score(item)
		}
		return total
	case map[string]any:
		total := 0
		for key, item := range node {
			total += len(key) + score(item)
		}
		return total
	default:
		panic("unknown JSON value")
	}
}

func collect(input []byte) int {
	reader := json.NewDecoder(bytes.NewReader(input))
	reader.UseNumber()
	var document any
	if err := reader.Decode(&document); err != nil {
		panic(err)
	}
	return score(document)
}

func main() {
	path := "fixtures/" + os.Args[1]
	data := load(path + ".json")
	want, err := strconv.Atoi(string(load(path + ".sum")))
	if err != nil {
		panic(err)
	}
	rounds, err := strconv.Atoi(os.Args[2])
	if err != nil || collect(data) != want {
		panic("invalid fixture")
	}
	start := time.Now()
	for i := 0; i < rounds; i++ {
		if collect(data) != want {
			panic("incorrect JSON result")
		}
	}
	fmt.Println(time.Since(start).Nanoseconds())
}
