int32 triple (int32 value) {
    return value * 3;
}

int main () {
    assert (Sample.Bridge.add (2, 3) == 5);
    string greeting = Sample.Bridge.greeting ("vala");
    assert (greeting == "hello vala");
    assert (Sample.Bridge.label () == "bridge");
    assert (Sample.Bridge.length ("h\xc3\xa9llo") == 6);
    string name = "loud";
    Sample.Bridge.shout (ref name);
    assert (name == "loud!");
    int32 count = 1;
    Sample.Bridge.count (ref count);
    assert (count == 2);
    bool flag = false;
    bool previous = Sample.Bridge.raise (ref flag);
    assert (flag && !previous);
    var point = Sample.Bridge.make_point (4, 5);
    assert (point.x == 4 && point.y == 5 && point.ready);
    assert (Sample.Bridge.sum (point) == 9);
    Sample.Bridge.move (ref point, 2);
    assert (point.x == 6);
    assert (Sample.Bridge.apply (triple, 7) == 21);
    print ("vala binding ok\n");
    return 0;
}
