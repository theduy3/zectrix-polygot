"""Ordered monthly Yomimon curriculum.

The NOTE4 record order is the flattened order of MONTHS. Month 1 is the
approved starter rotation. Later months only append gentler cards. Colors,
advanced insects and advanced jobs stay out: colors cannot be taught on a
monochrome panel, and those words are too advanced for the first curriculum.
"""


def allocate(plan, sequences):
    """Cut every lesson's ordered word sequence at the planned occurrence sizes."""
    positions = {name: 0 for name in sequences}
    month = []
    for day in plan:
        lessons = []
        for name, count in day:
            start = positions[name]
            end = start + count
            lessons.append(sequences[name][start:end])
            assert len(lessons[-1]) == count, (name, start, count)
            positions[name] = end
        month.append(lessons)
    for name, sequence in sequences.items():
        assert positions[name] == len(sequence), (name, positions[name], len(sequence))
    return month


def spread(layout, sequences):
    """Balance a month's additions across every matching topic occurrence.

    Month 1 has an approved hand-written rotation. Later additions are gentler
    and have no approved day assignment, so they are distributed round-robin to
    keep every day, including Sunday, growing at a similar pace.
    """
    occurrences = {name: [] for name in sequences}
    for day, topics in enumerate(layout):
        for topic, name in enumerate(topics):
            if name in occurrences:
                occurrences[name].append((day, topic))
    plan = [[(name, 0) for name in topics] for topics in layout]
    for name, sequence in sequences.items():
        places = occurrences[name]
        if not places:
            assert not sequence, name
            continue
        base, extra = divmod(len(sequence), len(places))
        position = 0
        for index, (day, topic) in enumerate(places):
            count = base + (index < extra)
            plan[day][topic] = (name, count)
            position += count
        assert position == len(sequence), name
    return allocate(plan, sequences)


BASE_LAYOUT = [
    ['animals', 'objects', 'fruit'],
    ['body', 'animals', 'transport'],
    ['transport', 'fruit', 'animals'],
    ['nature', 'objects', 'transport'],
    ['objects', 'transport', 'animals'],
    ['food', 'fruit', 'objects'],
    ['fruit', 'animals', 'transport'],
]

MONTH_THREE_LAYOUT = [list(day) for day in BASE_LAYOUT]
MONTH_THREE_LAYOUT[3][0] = 'jobs'
MONTH_THREE_LAYOUT[5][0] = 'jobs'


STARTERS = {
    'animals': [
        # Monday starter, then optional later-set animals.
        '0001', '0004', '0027', '0038', '0039', '0026', '0047',
        # Tuesday, Wednesday, Friday and Sunday starters.
        '0011', '0018', '0022', '0002', '0033', '0044',
        '0016', '0019', '0021', '0024', '0028',
        '0012', '0015', '0020', '0030', '0036', '0045',
    ],
    'objects': [
        # Monday starter and optional later-set objects.
        '0070', '0086', '0069', '0077', '0071',
        # Thursday, Friday and Saturday starters.
        '0075', '0078', '0083', '0089',
        '0091', '0092', '0101', '0103', '0106', '0093',
    ],
    'transport': [
        # Tuesday and Wednesday starters, then optional vehicles.
        '0114', '0111', '0118', '0127', '0116', '0108', '0109',
        '0110', '0112', '0115', '0117', '0120',
        # Thursday, Friday and Sunday starters.
        '0122', '0134', '0124', '0113',
    ],
    'fruit': [
        '0172', '0176', '0179', '0169', '0178',
        '0170', '0174', '0175', '0183',
        '0186', '0188', '0192', '0196', '0203',
    ],
    'nature': ['0208', '0209', '0216', '0211', '0213'],
    'food': ['0159', '0161', '0162', '0163', '0164', '0165'],
    'body': ['0218', '0231', '0230', '0217', '0226', '0224'],
}

MONTH_ONE_PLAN = [
    [('animals', 7), ('objects', 5), ('fruit', 5)],       # Monday
    [('body', 6), ('animals', 3), ('transport', 3)],      # Tuesday
    [('transport', 9), ('fruit', 4), ('animals', 3)],     # Wednesday
    [('nature', 5), ('objects', 4), ('transport', 2)],    # Thursday
    [('objects', 5), ('transport', 1), ('animals', 5)],   # Friday
    [('food', 6), ('fruit', 4), ('objects', 1)],          # Saturday
    [('fruit', 1), ('animals', 6), ('transport', 1)],     # Sunday
]

MONTH_TWO = {
    'animals': [
        # Familiar additions and gentle insects folded into the animal topic.
        '0005', '0046', '0043', '0037', '0053', '0057', '0060', '0051',
    ],
    'objects': ['0085', '0067', '0072', '0080', '0082', '0079', '0081', '0088', '0090', '0095'],
    'transport': ['0121', '0133', '0131', '0107'],
    'fruit': ['0173', '0180', '0189', '0195', '0202', '0197', '0200', '0201'],
    'nature': ['0207', '0210', '0212', '0214', '0215'],
    'food': ['0155', '0156', '0157', '0158', '0160', '0166'],
    'body': ['0221', '0220', '0222', '0223', '0225'],
}

MONTH_THREE = {
    'animals': ['0023', '0042', '0049', '0032', '0009', '0013', '0014', '0017'],
    'objects': ['0096', '0097', '0099', '0100', '0102', '0104', '0068', '0084'],
    'transport': ['0128', '0129', '0130', '0135'],
    'fruit': ['0167', '0168', '0171', '0177', '0181', '0182', '0184', '0185'],
    'body': ['0227', '0228', '0229', '0232', '0219'],
    'jobs': ['0151', '0146', '0139', '0145', '0142'],
    'nature': [], 'food': [],
}

MONTH_FOUR = {
    'animals': [
        '0029', '0031', '0034', '0041', '0048', '0050', '0040',
        '0010', '0025', '0003', '0006', '0007', '0008', '0035',
    ],
    'objects': ['0074', '0087', '0094', '0098', '0105'],
    'transport': ['0119', '0125', '0126', '0136'],
    'fruit': ['0187', '0190', '0191', '0193', '0194', '0198', '0199', '0204', '0205', '0206'],
    'body': [], 'nature': [], 'food': [],
}

MONTHS = [
    allocate(MONTH_ONE_PLAN, STARTERS),
    spread(BASE_LAYOUT, MONTH_TWO),
    spread(MONTH_THREE_LAYOUT, MONTH_THREE),
    spread(BASE_LAYOUT, MONTH_FOUR),
]

assert len(MONTHS) == 4
assert all(len(month) == 7 and all(len(day) == 3 for day in month) for month in MONTHS)
assert len({card for month in MONTHS for day in month for lesson in day for card in lesson}) == sum(
    len(lesson) for month in MONTHS for day in month for lesson in day
)
