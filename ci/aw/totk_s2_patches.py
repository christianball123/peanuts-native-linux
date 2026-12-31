# The Legend of Zelda: Tears of the Kingdom – Nintendo Switch 2 Edition: from Banana Native 97682971 (MIT), dm/games/0400F2C0115B6001/patches.py
# 1.4.3 main: its prerendered movies go through a neural upscaler, which held an Adreno GPU for 323 ms a picture (3 pictures a second). The function that makes it returns at once:
# both fields its draw and its teardown test stay 0, and the game draws the decoded picture itself, with a shader of its own
CUTS = {
  '6fc84352f8ff29908d3e708f11be183a': [
    (0x2c26a8c, '7f2303d5', 'c0035fd6', 'movie renderer: pacibsp -> ret (the neural upscaler is not made; the game draws the decoded picture itself)'),
  ],
}
