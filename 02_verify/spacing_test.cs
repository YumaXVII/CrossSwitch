using System.Drawing;

static partial class Translate {
    static int Main() {
        var clear = new[] { new Rectangle(0, 0, 40, 15), new Rectangle(44, 0, 42, 15) };
        var tight = new[] { clear[0], new Rectangle(41, 0, 42, 15) };
        if (!RestoresSpaces("EnergyShield", "Energy Shield", clear)) return 1;
        if (RestoresSpaces("EnergyShield", "Energy Shield", tight)) return 2;
        if (RestoresSpaces("292%", "29 2%", clear)) return 3;
        if (RestoresSpaces("EnergyShield", "Energy Shields", clear)) return 4;
        if (RestoresSpaces("+19%", "+19 %", clear)) return 5;
        var pixels = PadSelection(new byte[] { 10, 20, 30, 0 }, 1, 1, 8);
        if (pixels.Length != 17 * 17 * 4 || pixels[0] != 10 || pixels[3] != 255) return 6;
        return 0;
    }
}
