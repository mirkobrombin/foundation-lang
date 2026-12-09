package main

import (
	"fmt"
	"os"
)

func sieve() uint64 {
	const limit = 8_000_000
	composite := make([]byte, limit)
	for prime := 2; prime*prime < limit; prime++ {
		if composite[prime] == 0 {
			for multiple := prime * prime; multiple < limit; multiple += prime {
				composite[multiple] = 1
			}
		}
	}
	var count uint64
	for index := 2; index < limit; index++ {
		if composite[index] == 0 {
			count++
		}
	}
	return count
}

func matrix() uint64 {
	const size = 448
	left := make([]uint8, size*size)
	right := make([]uint8, size*size)
	for index := 0; index < size*size; index++ {
		left[index] = uint8(index % 29)
		right[index] = uint8((index*3 + 7) % 31)
	}
	var total uint64
	for row := 0; row < size; row++ {
		for column := 0; column < size; column++ {
			var dot uint64
			for k := 0; k < size; k++ {
				dot += uint64(left[row*size+k]) * uint64(right[column*size+k])
			}
			total += dot
		}
	}
	return total
}

func mandelbrot() uint64 {
	var total uint64
	for y := 0; y < 900; y++ {
		ci := float64(y-450) / 512.0
		for x := 0; x < 1200; x++ {
			cr := float64(x-770) / 512.0
			zr, zi := 0.0, 0.0
			var count uint64
			for count < 60 && zr*zr+zi*zi <= 4.0 {
				next := zr*zr - zi*zi + cr
				zi = 2.0*zr*zi + ci
				zr = next
				count++
			}
			total += count
		}
	}
	return total
}

func decimal(path string) uint64 {
	input, err := os.ReadFile(path)
	if err != nil {
		panic(err)
	}
	var total, value uint64
	for _, byteValue := range input {
		if byteValue == 10 {
			total += value
			value = 0
		} else {
			value = value*10 + uint64(byteValue-48)
		}
	}
	return total
}

func main() {
	if len(os.Args) < 2 {
		os.Exit(2)
	}
	name := os.Args[1]
	var result uint64
	switch name {
	case "sieve":
		result = sieve()
	case "matrix":
		result = matrix()
	case "mandelbrot":
		result = mandelbrot()
	case "decimal":
		result = decimal(os.Args[2])
	default:
		os.Exit(2)
	}
	fmt.Printf("%s %d\n", name, result)
}
