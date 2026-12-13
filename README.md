# WeatherStation_ESP32S3_LCD2004
based on info from https://www.youtube.com/watch?v=8txWH-ZVqIE&amp;t=1049s

       +-----------------------+              +-----------------------+
       |   ESP32-S3 SUPERMINI  |              |    AFIȘAJ LCD 20X4    |
       |     (Vedere de sus)   |              |   (Modulul I2C spate) |
       +-----------------------+              +-----------------------+
       |                       |              |                       |
       |  [ 5V ]---------------+------------->| [ VCC ]               |
       |  [ GND]---------------+------------->| [ GND ]               |
       |                       |              |                       |
       |  [ IO8 ] (SDA)--------+------------->| [ SDA ]               |
       |  [ IO9 ] (SCL)--------+------------->| [ SCL ]               |
       |                       |              |                       |
       +-----------------------+              +-----------------------+

![schematic](https://blogger.googleusercontent.com/img/a/AVvXsEjRLXeplGuV9KRGCj7Cf4tNWTu7NZRwCh11_xJRL4Yp72_3ApDE2uVP0b6btN2klZmSLDXFWLbDVemh4xL6aFzrBSmkuFz4fGrTdAmb2whSIjmz3o2amm9i-wMvkwGk8XCcWv5tqvrxQMskoUdDzo4hBMzEhxj1_N3W-VIJhMuDT2QBXc153d8xH6_w_mdj)

my articles: 
- https://nicuflorica.blogspot.com/2026/10/ceas-ntp-cu-cifre-mari-si-date-meteo-pe.html
- https://nicuflorica.blogspot.com/2026/11/ceas-ntp-cu-cifre-mari-animate-flip-si.html
- https://nicuflorica.blogspot.com/2026/11/ceas-ntp-cu-alte-cifre-mari-animate.html
- https://nicuflorica.blogspot.com/2026/11/ceas-ntp-cu-cifre-mari-animate-flip-si_02141883608.html
- https://nicuflorica.blogspot.com/2026/12/ceas-ntp-si-date-meteo-cu-caractere_0500671278.html

![real](https://blogger.googleusercontent.com/img/a/AVvXsEg_AF6JOlERqIvhbXnI8GdDuDxHprMaD5d4-5Nuapk4D6cC4NTDGiuIkFFOZ6QViAohP9KE2PrORXt-oKv293IiuFxhtW0abKfmS0KeCt-pLcKz5f58IoHb9xNdiBHK0a8wEnszuGmIxCZflbbIpotNwnZyxsokX5seI2BO7hWkMk2pv9bmsTl6Gk137FIO)
