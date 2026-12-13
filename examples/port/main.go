func main() {
    var notes []Note
    input := bufio.NewScanner(os.Stdin)
    for input.Scan() {
        fmt.Println(command(&notes, input.Text()))
    }
    if input.Err() != nil {
        os.Exit(1)
    }
}
