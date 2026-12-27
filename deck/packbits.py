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


def unpackbits(data, size):
    unpacked = bytearray()
    at = 0
    while at < len(data):
        token = data[at]
        at += 1
        count = token + 1 if token < 128 else token - 127
        if len(unpacked) + count > size:
            raise ValueError('packed frame exceeds its output size')
        if token < 128:
            if count > len(data) - at:
                raise ValueError('truncated literal run')
            unpacked.extend(data[at:at + count])
            at += count
        else:
            if at >= len(data):
                raise ValueError('truncated repeated run')
            unpacked.extend((data[at],) * count)
            at += 1
    if len(unpacked) != size:
        raise ValueError(f'packed frame produces {len(unpacked)} bytes, expected {size}')
    return bytes(unpacked)
