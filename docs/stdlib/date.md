# `std.date`

`std.date` has calendar dates, times of day, and moments with an offset from UTC. `std.time`
measures durations and reads the clock.

```foundation
import std.date

const day = date.NewDate(2028, 1, 31) else { return }
print(day.AddMonths(1).Text())
const moment = date.ParseRFC3339("2026-12-27T10:00:00+01:00") else { return }
print(date.HTTP(moment))
```

```foundation
struct Date {
    Year i64
    Month i64
    Day i64
    fn Days(self) i64
    fn Weekday(self) i64
    fn YearDay(self) i64
    fn Week(self) Week
    fn AddDays(self, days i64) Date
    fn AddMonths(self, months i64) Date
    fn Compare(self, other Date) i32
    fn Text(self) String
}

struct Week {
    Year i64
    Number i64
}

struct Clock {
    Hour i64
    Minute i64
    Second i64
    Nanosecond i64
}

struct Stamp {
    Unix i64
    Nanosecond i64
    Offset i64
    fn Date(self) Date
    fn Clock(self) Clock
    fn At(self, offset i64) Stamp
    fn AddSeconds(self, seconds i64) Stamp
    fn AddMonths(self, months i64) Stamp
    fn Compare(self, other Stamp) i32
    fn Text(self) String
}

fn IsLeap(year i64) bool
fn DaysIn(year i64, month i64) i64
fn NewDate(year i64, month i64, day i64) Option<Date>
fn FromDays(days i64) Date
fn ParseRFC3339(value String) Result<Stamp, String>
fn HTTP(stamp Stamp) String
fn ParseHTTP(value String) Result<Stamp, String>
fn Mail(stamp Stamp) String
fn ParseMail(value String) Result<Stamp, String>
fn Format(stamp Stamp, pattern String) String
fn Parse(value String, pattern String) Result<Stamp, String>
fn NewClock(hour i64, minute i64, second i64, nanosecond i64) Option<Clock>
fn Combine(date Date, clock Clock, offset i64) Stamp
fn FromUnix(seconds i64) Stamp
fn Now() Stamp
```

`NewDate` and `NewClock` return nothing for a date or a time that does not exist. `Weekday` is 1 for
Monday and 7 for Sunday, and `Week` follows ISO 8601. `AddMonths` stops at the last day of a shorter
month. A `Stamp` counts seconds from 1970 and carries its offset in seconds. `Compare` ignores the
offset.

There are no time zones by name, because their rules change more often than a release.

A pattern of `Format` and `Parse` uses these letters:

| Letters | Meaning | `Parse` |
| --- | --- | --- |
| `%Y` `%m` `%d` | year, month, day | yes |
| `%F` `%T` | `%Y-%m-%d`, `%H:%M:%S` | yes |
| `%H` `%M` `%S` | hour, minute, second | yes |
| `%I` `%p` | hour of twelve, `AM` or `PM` | yes |
| `%f` | microseconds | yes |
| `%B` `%b` | name of the month, short name | yes |
| `%A` `%a` | name of the day, short name | yes |
| `%z` | offset from UTC | yes |
| `%%` | a percent sign | yes |
| `%y` | last two digits of the year | no |
| `%j` `%u` | day of the year, day of the week | no |
| `%G` `%V` | ISO year and week | no |
| `%s` | seconds since 1970 | no |

Names are in English. Parts that a pattern leaves out are those of 1970-01-01T00:00:00Z.
