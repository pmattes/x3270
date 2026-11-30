#!/bin/bash

# Generate the fake client certificate and encrypted private key.

PASSWORD=clientpass

echo "***** Generating the key client.key"
openssl genrsa -aes256 -out client.key -passout pass:$PASSWORD 2048 2>&1

echo "***** Generating the req client.csr"
openssl req -new -key client.key -out client.csr -passin pass:$PASSWORD \
    -subj '/C=US/ST=Minnesota/L=Saint Paul/O=Fake Company/OU=IT Department/CN=client.fakecompany.com'

cat > client.ext << EOF
authorityKeyIdentifier=keyid,issuer
basicConstraints=CA:FALSE
keyUsage = digitalSignature, nonRepudiation, keyEncipherment, dataEncipherment
extendedKeyUsage = clientAuth
EOF

echo "***** Generating the cert client.crt"
openssl x509 -req -in client.csr -CA ../tls/myCA.pem -CAkey ../tls/myCA.key -CAcreateserial \
    -out client.crt -days 825 -sha256 -extfile client.ext -passin pass:1234
