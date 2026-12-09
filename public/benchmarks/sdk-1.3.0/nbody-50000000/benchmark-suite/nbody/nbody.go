package main

import (
	"fmt"
	"math"
	"os"
	"strconv"
)

type body struct{ x, y, z, vx, vy, vz, mass float64 }

func offset(bodies *[5]body) {
	var x, y, z float64
	for _, item := range bodies {
		x += item.vx * item.mass
		y += item.vy * item.mass
		z += item.vz * item.mass
	}
	sun := &bodies[0]
	sun.vx, sun.vy, sun.vz = -x/sun.mass, -y/sun.mass, -z/sun.mass
}

func advance(bodies *[5]body) {
	for i := 0; i < len(bodies); i++ {
		item := &bodies[i]
		for j := i + 1; j < len(bodies); j++ {
			other := &bodies[j]
			x, y, z := item.x-other.x, item.y-other.y, item.z-other.z
			squared := x*x + y*y + z*z
			factor := 0.01 / (squared * math.Sqrt(squared))
			left, right := other.mass*factor, item.mass*factor
			item.vx -= x * left
			item.vy -= y * left
			item.vz -= z * left
			other.vx += x * right
			other.vy += y * right
			other.vz += z * right
		}
		item.x += 0.01 * item.vx
		item.y += 0.01 * item.vy
		item.z += 0.01 * item.vz
	}
}

func energy(bodies *[5]body) float64 {
	total := 0.0
	for i, item := range bodies {
		total += 0.5 * item.mass * (item.vx*item.vx + item.vy*item.vy + item.vz*item.vz)
		for j := i + 1; j < len(bodies); j++ {
			other := bodies[j]
			x, y, z := item.x-other.x, item.y-other.y, item.z-other.z
			total -= item.mass * other.mass / math.Sqrt(x*x+y*y+z*z)
		}
	}
	return total
}

func main() {
	if len(os.Args) != 2 {
		os.Exit(2)
	}
	count, err := strconv.Atoi(os.Args[1])
	if err != nil || count < 1 || count > 50000000 {
		os.Exit(2)
	}
	bodies := initial
	offset(&bodies)
	fmt.Printf("%.9f\n", energy(&bodies))
	for step := 0; step < count; step++ {
		advance(&bodies)
	}
	fmt.Printf("%.9f\n", energy(&bodies))
}
