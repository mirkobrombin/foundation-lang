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
	order := [12]byte{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}
	var rotations [12]byte
	rank := n
	var maximum, checksum int64
	var sign int64 = 1
	for {
		for rank > 1 {
			rotations[rank-1] = byte(rank)
			rank--
		}
		var flips int64
		first := order[0]
		if first != 0 {
			if order[first] == 0 {
				flips = 1
			} else {
				work := order
				head := first
				for head != 0 {
					end := int(head)
					head, work[end] = work[end], head
					for left, right := 1, end-1; left < right; left, right = left+1, right-1 {
						work[left], work[right] = work[right], work[left]
					}
					flips++
				}
			}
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
