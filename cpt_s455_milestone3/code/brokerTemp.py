import time
import paho.mqtt.client as mqt
from ssl import *

SERVER_CA =  """
-----BEGIN CERTIFICATE-----
MIID2TCCAsGgAwIBAgIUOJ8X9RS4TVASQCae5qd1/ObkG2kwDQYJKoZIhvcNAQEL
BQAwfDELMAkGA1UEBhMCVVMxEzARBgNVBAgMCndhc2hpbmd0b24xETAPBgNVBAcM
CHJpY2hsYW5kMQwwCgYDVQQKDANXU1UxEDAOBgNVBAMMB1F1YW50dW0xJTAjBgkq
hkiG9w0BCQEWFmphY29iLmN1bGxpZ2FuQHdzdS5lZHUwHhcNMjYxMTE4MDYzNDU0
WhcNMjgwNDEzMDYzNDU0WjB8MQswCQYDVQQGEwJVUzETMBEGA1UECAwKd2FzaGlu
Z3RvbjERMA8GA1UEBwwIcmljaGxhbmQxDDAKBgNVBAoMA1dTVTEQMA4GA1UEAwwH
UXVhbnR1bTElMCMGCSqGSIb3DQEJARYWamFjb2IuY3VsbGlnYW5Ad3N1LmVkdTCC
ASIwDQYJKoZIhvcNAQEBBQADggEPADCCAQoCggEBALDhbNBG3TiTujeRG9aLXIo5
dNj8aAZi9t4TrgNeEnquZKyRYBCOzjq/5Na4Jn6olOC4KALvaq+F4LuUREjZlf9R
054lHxI7uz0HzuM8SjpOJNdwwYWJRNKkrxGt9qHAUqDuB2T0QLSSQHJhSaIx/xm1
jfraP397Jk88k9CCC0TQf1RLJedZZcbQDkUJBsvv+cX1zzHpw5/K0PkQy0ac06Fd
xWQYVcR+wR1l4iGmgstXj0SoIgzvdtiy/0QEuUyLw6R3TVfgvmBB2mfyCARwc8W9
aWblz8viJ+2qNp4zp6JyOAIDd9YhRFhfwCFR0DXks8NTAM8xdeOQcT56pVQV40kC
AwEAAaNTMFEwHQYDVR0OBBYEFMpSTrDVi2MIUeIRZk3ef6LKE39pMB8GA1UdIwQY
MBaAFMpSTrDVi2MIUeIRZk3ef6LKE39pMA8GA1UdEwEB/wQFMAMBAf8wDQYJKoZI
hvcNAQELBQADggEBAJFn4VcLRrQYGEEmZn3pz91n+sm8TgC+nYZBV4YEZTKYCdQ7
fdgdVzWpCeF5iw7zYPOXg+ZItHuOfjRkeTIIKTBJ3X1k9N9nh4S3DEIzXzwMzZ3r
N6h6VhzaMnO4C731MlNxndSWzqgjZGbLqRCk17N2NVYtOcTdxYjCVBkmMd4Bl9UU
O0afwz5vd3TiyqG5POqGcRcIjkjOhvq1B13fCX3jMuPPX5lo8ADchbviC3opQhNS
s+RKZ/qXPaJr9yvf1Or+rBLeH93L4mnK+AiD9YcJCiVV29DDS1hImWIwlQoZZ0hl
tdVJ7+IzPWhEFFqpVBYOq5S1ghzs4JyW+BgQHzY=
-----END CERTIFICATE-----
"""

context = create_default_context(cadata=SERVER_CA)
context.check_hostname = False
context.verify_flags &= ~VERIFY_X509_STRICT

def on_message(client, userdata, msg):
    payload = msg.payload.decode()
    print(f"Received message on topic '{msg.topic}': {payload}")

def on_connect(client, userdata, flags, reason_code, properties=None):
    print(f"Connected with result code {reason_code}")

client = mqt.Client(mqt.CallbackAPIVersion.VERSION2)
client.on_connect = on_connect
client.on_message = on_message

context.load_cert_chain(
    certfile="brokerTemp.crt",
    keyfile="brokerTem.key"
)

client.tls_set_context(context)

client.connect("127.0.0.1", 8883, 60)

client.loop_start()

while True:
        time.sleep(5)
        temp = 0.0

        with open("/sys/class/thermal/thermal_zone0/temp", "r") as file:
                temp = float(file.read())/1000.0

        print(temp)
        client.publish("BrokerTemp", temp)