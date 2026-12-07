package main

import "fmt"

func convert(timestamp, origin, base uint64) uint64 {
	return base + (timestamp-origin)*48000/1000000000
}

func main() {
	var checksum uint64
	var timestamp uint64 = 1000000000000
	for index := uint64(0); index < 120000000; index++ {
		checksum ^= convert(timestamp, 999999000000, 7)
		timestamp += 20833 + (index & 7)
	}
	fmt.Printf("timestamps %d\n", checksum)
}
