package main

import (
	"fmt"
	"os"
)

func finish(zr, zi, cr, ci float64, count uint64) uint64 {
	for count < 60 && float64(zr*zr)+float64(zi*zi) <= 4.0 {
		next := float64(zr*zr) - float64(zi*zi) + cr
		zi = float64((2.0*zr)*zi) + ci
		zr = next
		count++
	}
	return count
}

func orbit(cr, ci float64) uint64 {
	return finish(float64(cr*cr)-float64(ci*ci)+cr, float64((2.0*cr)*ci)+ci, cr, ci, 2)
}

func pair(a, b, ci float64) (uint64, uint64) {
	ar, ai := float64(a*a)-float64(ci*ci)+a, float64((2.0*a)*ci)+ci
	br, bi := float64(b*b)-float64(ci*ci)+b, float64((2.0*b)*ci)+ci
	count := uint64(2)
	for count < 60 && float64(ar*ar)+float64(ai*ai) <= 4.0 && float64(br*br)+float64(bi*bi) <= 4.0 {
		nextA := float64(ar*ar) - float64(ai*ai) + a
		nextB := float64(br*br) - float64(bi*bi) + b
		ai = float64((2.0*ar)*ai) + ci
		bi = float64((2.0*br)*bi) + ci
		ar, br = nextA, nextB
		count++
	}
	return finish(ar, ai, a, ci, count), finish(br, bi, b, ci, count)
}

func interior(cr, ci float64) bool {
	x, yy := cr-0.25, float64(ci*ci)
	q, bulb := float64(x*x)+yy, cr+1.0
	return float64(q*(q+x)) < float64(yy*0.25)-1e-12 ||
		float64(bulb*bulb)+yy < 0.0625-1e-12
}

func main() {
	var total uint64
	if len(os.Args) > 1 && os.Args[1] == "verify" {
		for y := 0; y < 900; y++ {
			ci := float64(y-450) / 512.0
			for x := 0; x < 1200; x += 2 {
				a, b := float64(x-770)/512.0, float64(x-769)/512.0
				left, right := pair(a, b, ci)
				if left != finish(0, 0, a, ci, 0) || right != finish(0, 0, b, ci, 0) ||
					(interior(a, ci) && left != 60) || (interior(b, ci) && right != 60) {
					panic("orbit pairing changed an escape count")
				}
				total += left + right
			}
		}
	} else {
		for y := 0; y <= 450; y++ {
			ci := float64(y-450) / 512.0
			var row uint64
			for x := 0; x < 1200; x += 2 {
				a, b := float64(x-770)/512.0, float64(x-769)/512.0
				la, lb := interior(a, ci), interior(b, ci)
				if la || lb {
					if la {
						row += 60
					} else {
						row += orbit(a, ci)
					}
					if lb {
						row += 60
					} else {
						row += orbit(b, ci)
					}
				} else {
					left, right := pair(a, b, ci)
					row += left + right
				}
			}
			if y != 0 && y != 450 {
				row *= 2
			}
			total += row
		}
	}
	fmt.Printf("mandelbrot %d\n", total)
}
