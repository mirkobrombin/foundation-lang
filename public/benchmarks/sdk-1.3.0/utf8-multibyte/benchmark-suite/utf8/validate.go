package main

import (
	"fmt"
	"os"
	"strconv"
	"unicode/utf8"
)

func main() {
	data, err := os.ReadFile(os.Args[1])
	if err != nil {
		panic(err)
	}
	repeats, err := strconv.Atoi(os.Args[2])
	if err != nil {
		panic(err)
	}
	valid := 0
	for i := 0; i < repeats; i++ {
		if utf8.Valid(data) {
			valid++
		}
	}
	fmt.Println(valid)
}
