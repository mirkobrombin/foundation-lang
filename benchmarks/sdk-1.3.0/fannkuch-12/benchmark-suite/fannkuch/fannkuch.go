package main

import (
	"fmt"
	"os"
	"strconv"
)

func main() {
	if len(os.Args) != 2 {
		os.Exit(2)
	}
	n, err := strconv.Atoi(os.Args[1])
	if err != nil || n < 2 || n > 12 {
		os.Exit(2)
	}
	order := [12]int{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}
	var rotations [12]int
	rank := n
	var maximum, checksum int64
	var sign int64 = 1
	for {
		for rank > 1 {
			rotations[rank-1] = rank
			rank--
		}
		work := order
		var flips int64
		for work[0] != 0 {
			for left, right := 0, work[0]; left < right; left, right = left+1, right-1 {
				work[left], work[right] = work[right], work[left]
			}
			flips++
		}
		if flips > maximum {
			maximum = flips
		}
		checksum += sign * flips
		sign = -sign

		for rank < n {
			first := order[0]
			for index := 0; index < rank; index++ {
				order[index] = order[index+1]
			}
			order[rank] = first
			rotations[rank]--
			if rotations[rank] != 0 {
				break
			}
			rank++
		}
		if rank == n {
			break
		}
	}
	fmt.Printf("%d\nPfannkuchen(%d) = %d\n", checksum, n, maximum)
}
