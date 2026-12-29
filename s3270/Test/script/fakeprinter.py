# Fake printer, updates a file and waits 5 seconds

import sys
import time

# First argument is the file to write, the rest are the contents.
with open(sys.argv[1], 'w') as f:
    f.write(' '.join(sys.argv[2:]) + '\n')
time.sleep(5)
