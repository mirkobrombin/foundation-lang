package main

import (
	"io"
	"os"
	"strconv"
)

type writer struct {
	data [65536]byte
	used int
}

func (w *writer) flush() {
	if _, err := w.write(w.data[:w.used]); err != nil {
		panic(err)
	}
	w.used = 0
}

func (w *writer) write(data []byte) (int, error) {
	return os.Stdout.Write(data)
}

func (w *writer) reserve(length int) []byte {
	if w.used > len(w.data)-length {
		w.flush()
	}
	start := w.used
	w.used += length
	return w.data[start:w.used]
}

func (w *writer) header(value string) {
	w.flush()
	if _, err := io.WriteString(os.Stdout, value); err != nil {
		panic(err)
	}
}

func fillRepeat(line []byte, template string, position int) int {
	for column := 0; column < len(line)-1; column++ {
		line[column] = template[position]
		position++
		if position == len(template) {
			position = 0
		}
	}
	line[len(line)-1] = '\n'
	return position
}

func (w *writer) repeat(length uint64, template string) {
	position := 0
	periodBases := uint64(len(template) * 60)
	if length >= periodBases {
		period := make([]byte, len(template)*61)
		for row := 0; row < len(template); row++ {
			position = fillRepeat(period[row*61:(row+1)*61], template, position)
		}
		for length >= periodBases {
			copy(w.reserve(len(period)), period)
			length -= periodBases
		}
	}
	for length != 0 {
		width := int(min(length, 60))
		position = fillRepeat(w.reserve(width+1), template, position)
		length -= uint64(width)
	}
}

func iubTail(sample float64, limits *[15]float64) int {
	if sample < limits[9] {
		if sample < limits[6] {
			if sample < limits[5] {
				if sample < limits[4] {
					return 4
				}
				return 5
			}
			return 6
		}
		if sample < limits[8] {
			if sample < limits[7] {
				return 7
			}
			return 8
		}
		return 9
	}
	if sample < limits[12] {
		if sample < limits[11] {
			if sample < limits[10] {
				return 10
			}
			return 11
		}
		return 12
	}
	if sample < limits[13] {
		return 13
	}
	return 14
}

func (w *writer) weighted(length uint64, symbols string, weights []float64, seed *uint32) {
	var limits [15]float64
	total := 0.0
	for i, weight := range weights {
		total += weight
		limits[i] = total
	}
	iub := len(weights) == 15
	localSeed := *seed
	for length != 0 {
		width := int(min(length, 60))
		line := w.reserve(width + 1)
		for column := 0; column < width; column++ {
			localSeed = (localSeed*3877 + 29573) % 139968
			sample := float64(localSeed) / 139968.0
			selected := 0
			if iub && sample >= limits[3] {
				selected = iubTail(sample, &limits)
			} else {
				if sample >= limits[0] {
					selected++
				}
				if sample >= limits[1] {
					selected++
				}
				if sample >= limits[2] {
					selected++
				}
			}
			line[column] = symbols[selected]
		}
		line[width] = '\n'
		length -= uint64(width)
	}
	*seed = localSeed
}

func main() {
	if len(os.Args) != 2 {
		os.Exit(2)
	}
	n, err := strconv.ParseUint(os.Args[1], 10, 64)
	if err != nil || n > 25000000 {
		os.Exit(2)
	}
	w := writer{}
	seed := uint32(42)
	w.header(">ONE Homo sapiens alu\n")
	w.repeat(2*n, "GGCCGGGCGCGGTGGCTCACGCCTGTAATCCCAGCACTTTGGGAGGCCGAGGCGGGCGGATCACCTGAGGTCAGGAGTTCGAGACCAGCCTGGCCAACATGGTGAAACCCCGTCTCTACTAAAAATACAAAAATTAGCCGGGCGTGGTGGCGCGCGCCTGTAATCCCAGCTACTCGGGAGGCTGAGGCAGGAGAATCGCTTGAACCCGGGAGGCGGAGGTTGCAGTGAGCCGAGATCGCGCCACTGCACTCCAGCCTGGGCGACAGAGCGAGACTCCGTCTCAAAAA")
	w.header(">TWO IUB ambiguity codes\n")
	w.weighted(3*n, "acgtBDHKMNRSVWY", []float64{
		0.27, 0.12, 0.12, 0.27, 0.02, 0.02, 0.02, 0.02, 0.02, 0.02, 0.02, 0.02, 0.02, 0.02, 0.02,
	}, &seed)
	w.header(">THREE Homo sapiens frequency\n")
	w.weighted(5*n, "acgt", []float64{0.3029549426680, 0.1979883004921, 0.1975473066391, 0.3015094502008}, &seed)
	w.flush()
}
