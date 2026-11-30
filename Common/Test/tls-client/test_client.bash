#!/bin/bash

# Run a test client, exercising the generated certificate.
openssl s_client -CAfile ../tls/myCA.pem -cert client.crt -key client.key -verify 1 -port 9998 -state
