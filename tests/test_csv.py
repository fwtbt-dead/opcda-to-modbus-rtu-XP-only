import csv, io

def parse_csv(text):
    r = csv.reader(io.StringIO(text), delimiter=';')
    rows = list(r)
    return rows

def test_example():
    with open('docs/register-map.example.csv') as f:
        rows = parse_csv(f.read())
    assert rows[0][0] == 'address'
    assert len(rows) > 1

if __name__ == '__main__':
    test_example()
    print('CSV test OK')