#!/bin/bash

# Run a test server to exercise the server cert, requiring a valid client cert.
openssl s_server -cert ../tls/TEST.crt -key ../tls/TEST.key -port 9998 -CAfile ../tls/myCA.pem -Verify 1 -state -msg
