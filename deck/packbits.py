def packbits(data):
    packed = bytearray()
    at = 0
    while at < len(data):
        run = 1
        while at + run < len(data) and data[at + run] == data[at] and run < 128:
            run += 1
        if run >= 3:
            packed.extend((127 + run, data[at]))
            at += run
            continue
        literal_start = at
        at += run
        while at < len(data) and at - literal_start < 128:
            run = 1
            while at + run < len(data) and data[at + run] == data[at] and run < 128:
                run += 1
            if run >= 3 or at - literal_start + run > 128:
                break
            at += run
        count = at - literal_start
        packed.append(count - 1)
        packed.extend(data[literal_start:at])
    return bytes(packed)
