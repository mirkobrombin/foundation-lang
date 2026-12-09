package main

import (
	"fmt"
	"math"
	"os"
	"strconv"
)

func product(dst, src []float64, transpose bool) {
	for row := range dst {
		r := float64(row)
		shift, unit := r, 1.0
		if transpose {
			shift, unit = 0.0, 2.0
		}
		denominator := r*(r+1)*0.5 + shift + 1
		delta := r + unit
		sum := 0.0
		for _, value := range src {
			sum += value / denominator
			denominator += delta
			delta++
		}
		dst[row] = sum
	}
}

func gram(dst, src, scratch []float64) {
	product(scratch, src, false)
	product(dst, scratch, true)
}

func spectralNorm(size int) float64 {
	u := make([]float64, size)
	v := make([]float64, size)
	scratch := make([]float64, size)
	for i := range u {
		u[i] = 1
	}
	for iteration := 0; iteration < 10; iteration++ {
		gram(v, u, scratch)
		gram(u, v, scratch)
	}
	uv, vv := 0.0, 0.0
	for i, value := range v {
		uv += u[i] * value
		vv += value * value
	}
	return math.Sqrt(uv / vv)
}

func main() {
	if len(os.Args) != 2 {
		os.Exit(2)
	}
	size, err := strconv.Atoi(os.Args[1])
	if err != nil || size == 0 || size > 8192 {
		os.Exit(2)
	}
	fmt.Printf("%.17g\n", spectralNorm(size))
}
