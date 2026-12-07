using System;
using System.Diagnostics;
using System.IO;
using System.Text;
using System.Text.Json;

static int Score(JsonElement value)
{
    switch (value.ValueKind)
    {
        case JsonValueKind.Null: return 1;
        case JsonValueKind.True: return 13;
        case JsonValueKind.False: return 7;
        case JsonValueKind.Number: return value.GetRawText().Length;
        case JsonValueKind.String: return Encoding.UTF8.GetByteCount(value.GetString()!);
        case JsonValueKind.Array:
        {
            int sum = 0;
            foreach (JsonElement child in value.EnumerateArray()) sum += Score(child);
            return sum;
        }
        case JsonValueKind.Object:
        {
            int sum = 0;
            foreach (JsonProperty property in value.EnumerateObject())
                sum += Encoding.UTF8.GetByteCount(property.Name) + Score(property.Value);
            return sum;
        }
        default: throw new InvalidDataException("unknown JSON value");
    }
}

static int Collect(byte[] buffer)
{
    using JsonDocument document = JsonDocument.Parse(buffer);
    return Score(document.RootElement);
}

string path = "fixtures/" + args[0];
byte[] input = File.ReadAllBytes(path + ".json");
int expected = int.Parse(File.ReadAllText(path + ".sum"));
int iterations = int.Parse(args[1]);
if (Collect(input) != expected) throw new InvalidDataException("incorrect JSON result");
long start = Stopwatch.GetTimestamp();
for (int i = 0; i < iterations; i++)
    if (Collect(input) != expected) throw new InvalidDataException("incorrect JSON result");
long ticks = Stopwatch.GetTimestamp() - start;
Console.WriteLine((long)(ticks * (1000000000.0 / Stopwatch.Frequency)));
