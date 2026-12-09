use std::io::{self, Write};

struct Writer<T> {
    stream: T,
    data: [u8; 65536],
    used: usize,
}

impl<T: Write> Writer<T> {
    fn flush(&mut self) {
        self.stream.write_all(&self.data[..self.used]).unwrap();
        self.used = 0;
    }

    fn reserve_line(&mut self, length: usize) -> &mut [u8] {
        if self.used > self.data.len() - length { self.flush(); }
        let start = self.used;
        self.used += length;
        &mut self.data[start..self.used]
    }

    fn header(&mut self, value: &[u8]) {
        self.flush();
        self.stream.write_all(value).unwrap();
    }

    fn repeat(&mut self, n: u64, template: &[u8]) {
        let mut index = 0;
        let mut remaining = n;
        let period_bases = (template.len() * 60) as u64;
        if remaining >= period_bases {
            let period_bytes = template.len() * 61;
            let mut period = vec![0; period_bytes];
            for line in period.chunks_exact_mut(61) {
                for byte in &mut line[..60] {
                    *byte = template[index];
                    index += 1;
                    if index == template.len() { index = 0; }
                }
                line[60] = b'\n';
            }
            while remaining >= period_bases {
                self.reserve_line(period_bytes).copy_from_slice(&period);
                remaining -= period_bases;
            }
        }
        while remaining != 0 {
            let width = remaining.min(60) as usize;
            let (line, newline) = self.reserve_line(width + 1).split_at_mut(width);
            for byte in line {
                *byte = template[index];
                index += 1;
                if index == template.len() { index = 0; }
            }
            newline[0] = b'\n';
            remaining -= width as u64;
        }
    }

    fn weighted(&mut self, n: u64, symbols: &[u8; 15], weights: &[f64; 15], seed: &mut u32) {
        let mut cumulative = [0.0; 15];
        let mut total = 0.0;
        for (index, weight) in weights.iter().enumerate() {
            total += weight;
            cumulative[index] = total;
        }
        let mut local_seed = *seed;
        let mut remaining = n;
        while remaining != 0 {
            let width = remaining.min(60) as usize;
            let (line, newline) = self.reserve_line(width + 1).split_at_mut(width);
            for byte in line {
                local_seed = (local_seed * 3877 + 29573) % 139968;
                let sample = f64::from(local_seed) / 139968.0;
                let mut selected = 4;
                if sample >= cumulative[3] {
                    selected = if sample < cumulative[9] {
                        if sample < cumulative[6] {
                            if sample < cumulative[5] {
                                if sample < cumulative[4] {
                                    4
                                } else {
                                    5
                                }
                            } else {
                                6
                            }
                        } else {
                            if sample < cumulative[8] {
                                if sample < cumulative[7] {
                                    7
                                } else {
                                    8
                                }
                            } else {
                                9
                            }
                        }
                    } else {
                        if sample < cumulative[12] {
                            if sample < cumulative[11] {
                                if sample < cumulative[10] {
                                    10
                                } else {
                                    11
                                }
                            } else {
                                12
                            }
                        } else {
                            if sample < cumulative[13] {
                                13
                            } else {
                                14
                            }
                        }
                    };
                } else {
                    selected = (sample >= cumulative[0]) as usize +
                               (sample >= cumulative[1]) as usize +
                               (sample >= cumulative[2]) as usize;
                }
                *byte = symbols[selected];
            }
            newline[0] = b'\n';
            remaining -= width as u64;
        }
        *seed = local_seed;
    }
    fn weighted_four(&mut self, n: u64, symbols: &[u8; 4], weights: &[f64; 4], seed: &mut u32) {
        let mut cumulative = [0.0; 15];
        let mut total = 0.0;
        for (index, weight) in weights.iter().enumerate() {
            total += weight;
            cumulative[index] = total;
        }
        let mut local_seed = *seed;
        let mut remaining = n;
        while remaining != 0 {
            let width = remaining.min(60) as usize;
            let (line, newline) = self.reserve_line(width + 1).split_at_mut(width);
            for byte in line {
                local_seed = (local_seed * 3877 + 29573) % 139968;
                let sample = f64::from(local_seed) / 139968.0;
                let selected = (sample >= cumulative[0]) as usize +
                           (sample >= cumulative[1]) as usize +
                           (sample >= cumulative[2]) as usize;
                *byte = symbols[selected];
            }
            newline[0] = b'\n';
            remaining -= width as u64;
        }
        *seed = local_seed;
    }
}

fn main() {
    let n: u64 = std::env::args().nth(1).unwrap().parse().unwrap();
    assert!(n <= 25000000);
    let mut writer = Writer { stream: io::stdout().lock(), data: [0; 65536], used: 0 };
    let mut seed = 42;
    writer.header(b">ONE Homo sapiens alu\n");
    writer.repeat(2 * n, b"GGCCGGGCGCGGTGGCTCACGCCTGTAATCCCAGCACTTTGGGAGGCCGAGGCGGGCGGATCACCTGAGGTCAGGAGTTCGAGACCAGCCTGGCCAACATGGTGAAACCCCGTCTCTACTAAAAATACAAAAATTAGCCGGGCGTGGTGGCGCGCGCCTGTAATCCCAGCTACTCGGGAGGCTGAGGCAGGAGAATCGCTTGAACCCGGGAGGCGGAGGTTGCAGTGAGCCGAGATCGCGCCACTGCACTCCAGCCTGGGCGACAGAGCGAGACTCCGTCTCAAAAA");
    writer.header(b">TWO IUB ambiguity codes\n");
    writer.weighted(3 * n, b"acgtBDHKMNRSVWY", &[
        0.27, 0.12, 0.12, 0.27, 0.02, 0.02, 0.02, 0.02, 0.02, 0.02, 0.02, 0.02, 0.02, 0.02, 0.02,
    ], &mut seed);
    writer.header(b">THREE Homo sapiens frequency\n");
    writer.weighted_four(5 * n, b"acgt", &[0.3029549426680, 0.1979883004921, 0.1975473066391, 0.3015094502008], &mut seed);
    writer.flush();
}
