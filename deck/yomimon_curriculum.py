"""Ordered monthly Yomimon curriculum.

The NOTE4 record order is the flattened order of MONTHS. Month 1 is the
approved starter rotation. Later months only append gentler cards. Colors,
advanced insects and advanced jobs stay out: colors cannot be taught on a
monochrome panel, and those words are too advanced for the first curriculum.
"""


def allocate(plan, sequences):
    """Cut every lesson's ordered word sequence at the planned occurrence sizes.

    Cards may repeat deliberately inside the communication curriculum. The
    sequence is therefore chunked by total occurrence size, while exact manual
    repetition is checked separately by the curriculum tests.
    """
    positions = {name: 0 for name in sequences}
    month = []
    for day in plan:
        lessons = []
        for name, count in day:
            if not name:
                lessons.append([])
                continue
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
    """Balance a month's additions across matching topic occurrences.

    Review occurrences repeat month-1 words and do not receive new additions.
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
        for index, (day, topic) in enumerate(places):
            plan[day][topic] = (name, base + (index < extra))
    return allocate(plan, sequences)

BASE_LAYOUT = [
    ['talk', 'animals', 'objects', 'fruit', 'talk_review'],
    ['talk', 'body', 'animals', 'transport', 'talk_review'],
    ['talk', 'transport', 'fruit', 'animals', 'shapes'],
    ['talk', 'nature', 'objects', 'transport', 'shapes'],
    ['talk', 'objects', 'transport', 'animals', 'talk_review'],
    ['talk', 'food', 'fruit', 'objects', 'talk_review'],
    ['talk', 'fruit', 'animals', 'transport', 'shapes'],
]

MONTH_THREE_LAYOUT = [list(day) for day in BASE_LAYOUT]
# Useful jobs join the ordinary object slots instead of replacing the
# prioritized Talk and Shapes topics.
MONTH_THREE_LAYOUT[3][2] = 'jobs'
MONTH_THREE_LAYOUT[5][3] = 'jobs'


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
    'talk': [
        # Daily core plus focus words. The four greetings repeat every day.
        'TALK001', 'TALK002', 'TALK003', 'TALK004', 'TALK005', 'TALK006',
        'TALK001', 'TALK002', 'TALK003', 'TALK004', 'TALK007', 'TALK008',
        'TALK001', 'TALK002', 'TALK003', 'TALK004', 'TALK009', 'TALK010',
        'TALK001', 'TALK002', 'TALK003', 'TALK004', 'TALK011', 'TALK012',
        'TALK001', 'TALK002', 'TALK003', 'TALK004', 'TALK013', 'TALK014',
        'TALK001', 'TALK002', 'TALK003', 'TALK004', 'TALK015', 'TALK016',
        'TALK001', 'TALK002', 'TALK003', 'TALK004', 'TALK017', 'TALK018',
    ],
    'talk_review': [
        'TALK005', 'TALK006',
        'TALK001', 'TALK002',
        'TALK009', 'TALK010',
        'TALK005', 'TALK006',
    ],
    'shapes': ['SHAPE001', 'SHAPE002', 'SHAPE003', 'SHAPE004', 'SHAPE005', 'SHAPE006', 'SHAPE007', 'SHAPE008'],
}

MONTH_ONE_PLAN = [
    [('talk', 6), ('animals', 7), ('objects', 5), ('fruit', 5), ('talk_review', 2)],
    [('talk', 6), ('body', 6), ('animals', 3), ('transport', 3), ('talk_review', 2)],
    [('talk', 6), ('transport', 9), ('fruit', 4), ('animals', 3), ('shapes', 3)],
    [('talk', 6), ('nature', 5), ('objects', 4), ('transport', 2), ('shapes', 2)],
    [('talk', 6), ('objects', 5), ('transport', 1), ('animals', 5), ('talk_review', 2)],
    [('talk', 6), ('food', 6), ('fruit', 4), ('objects', 1), ('talk_review', 2)],
    [('talk', 6), ('fruit', 1), ('animals', 6), ('transport', 1), ('shapes', 3)],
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
    'talk': ['TALK019', 'TALK020', 'TALK021', 'TALK022'],
    'talk_review': [],
    'shapes': [],
}

MONTH_THREE = {
    'animals': ['0023', '0042', '0049', '0032', '0009', '0013', '0014', '0017'],
    'objects': ['0096', '0097', '0099', '0100', '0102', '0104', '0068', '0084'],
    'transport': ['0128', '0129', '0130', '0135'],
    'fruit': ['0167', '0168', '0171', '0177', '0181', '0182', '0184', '0185'],
    'body': ['0227', '0228', '0229', '0232', '0219'],
    'jobs': ['0151', '0146', '0139', '0145', '0142'],
    'talk': ['TALK023', 'TALK024', 'TALK025', 'TALK026'],
    'talk_review': [],
    'shapes': ['SHAPE009', 'SHAPE010', 'SHAPE011', 'SHAPE012'],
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
    'body': [], 'nature': [], 'food': [], 'talk': [], 'talk_review': [], 'shapes': [],
}

MONTHS = [
    allocate(MONTH_ONE_PLAN, STARTERS),
    spread(BASE_LAYOUT, MONTH_TWO),
    spread(MONTH_THREE_LAYOUT, MONTH_THREE),
    spread(BASE_LAYOUT, MONTH_FOUR),
]

assert len(MONTHS) == 4
assert all(len(month) == 7 and all(len(day) == 5 for day in month) for month in MONTHS)
# Talk repetitions are deliberate. Every Yomimon and Shapes card still appears once.
assert len({card for month in MONTHS for day in month for lesson in day for card in lesson
            if not card.startswith('TALK')}) == sum(
    1 for month in MONTHS for day in month for lesson in day
    for card in lesson if not card.startswith('TALK')
)
