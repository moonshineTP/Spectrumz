/**
 * @file l3gd20.cs
 * @brief Renode model of the DISC1's gyroscope: the L3GD20, or the I3G4250D by WhoAmI.
 *
 * `include` this file before loading kit_io.repl, which names the class. Renode 1.17.1 has no
 * SPI gyroscope, so this covers what ST's BSP driver touches: identity, CTRL1-5, STATUS and
 * the six output bytes. SPI5 is also the LCD's bus, so the model hears only the bytes sent
 * while its chip select (PC1) is low.
 *
 * Rates are the sensor's own axes, right-hand rule. On the kit Z points into the screen, away from
 * the viewer (user, 30-12-2026: the cat leaned the wrong way until the firmware kept the sign), so
 * turning the kit clockwise as the viewer sees it is a POSITIVE RateZ, and GYRO_SIGN is +1.
 */
using System;
using Antmicro.Renode.Core;
using Antmicro.Renode.Peripherals.SPI;

namespace Antmicro.Renode.Peripherals.Sensors
{
    /** @brief The gyroscope's register file behind the SPI address byte. */
    public class L3GD20 : ISPIPeripheral, IGPIOReceiver
    {
        /** @brief Powers up deselected, with the datasheet's reset values. */
        public L3GD20()
        {
            Reset();
        }

        /** @brief Restores the registers; the turn rates belong to the world, so they stay. */
        public void Reset()
        {
            Array.Clear(registers, 0, registers.Length);
            registers[Ctrl1] = 0x07; // all axes on, powered down
            selected = false;
            addressNext = true;
            random = new Random(NoiseSeed);
        }

        /** @brief Chip select from PC1: active low, and its rising edge ends a transaction. */
        public void OnGPIO(int number, bool value)
        {
            selected = !value;
            if(value)
            {
                FinishTransmission();
            }
        }

        /** @brief The next byte is an address again. */
        public void FinishTransmission()
        {
            addressNext = true;
        }

        /**
         * @brief One byte each way. The first byte of a transaction is the address: bit 7 reads,
         * bit 6 auto-increments, bits 5..0 name the register.
         */
        public byte Transmit(byte data)
        {
            // The LCD's bytes pass by on the same bus
            if(!selected)
            {
                return 0;
            }
            if(addressNext)
            {
                reading = (data & 0x80) != 0;
                increment = (data & 0x40) != 0;
                address = data & 0x3F;
                addressNext = false;
                // One sample per transaction, so the six output bytes belong together
                if(reading)
                {
                    Sample();
                }
                return 0;
            }
            byte result = 0;
            if(reading)
            {
                result = Read(address);
            }
            else if(address >= Ctrl1)
            {
                registers[address] = data;
            }
            if(increment)
            {
                address = (address + 1) & 0x3F;
            }
            return result;
        }

        /** @brief Identity, status and output are computed; the rest reads back as written. */
        private byte Read(int register)
        {
            if(register == WhoAmIRegister)
            {
                return WhoAmI;
            }
            if(register == StatusRegister)
            {
                return (byte)(Powered ? 0x0F : 0x00);
            }
            if(register >= OutXLow && register < OutXLow + 6)
            {
                var index = register - OutXLow;
                // CTRL4.BLE swaps which half sits at the lower address
                var highHalf = (index % 2 == 1) != ((registers[Ctrl4] & 0x40) != 0);
                var value = sample[index / 2];
                return (byte)(highHalf ? value >> 8 : value);
            }
            return registers[register];
        }

        /** @brief Turns the three rates into raw counts, as CTRL1 and CTRL4 configure them. */
        private void Sample()
        {
            // CTRL4.FS: 250, 500 or 2000 dps, in millionths of a degree a second per count
            var scale = (registers[Ctrl4] >> 4) & 3;
            var microPerCount = scale == 0 ? 8750L : scale == 1 ? 17500L : 70000L;
            var rates = new[] { RateX, RateY, RateZ };
            var enables = new[] { 0x02, 0x01, 0x04 }; // CTRL1 bits for X, Y, Z
            for(var axis = 0; axis < 3; axis++)
            {
                var counts = 0L;
                if(Powered && (registers[Ctrl1] & enables[axis]) != 0)
                {
                    var rate = (long)rates[axis] + random.Next(-Noise, Noise + 1);
                    counts = (long)Math.Round(rate * 1000.0 / microPerCount);
                }
                sample[axis] = (short)Math.Max(short.MinValue, Math.Min(short.MaxValue, counts));
            }
        }

        // What a script turns: thousandths of a degree a second
        public int RateX { get; set; }
        public int RateY { get; set; }
        public int RateZ { get; set; } // + is clockwise as the viewer sees it

        // Uniform noise on every axis, plus or minus this many mdps; fixed seed, so runs repeat
        public int Noise { get; set; }

        // 0xD4 is the L3GD20, 0xD3 the I3G4250D of newer kits
        public byte WhoAmI { get; set; } = 0xD4;

        // What a script checks: the BSP turns the high-pass on, and it would swallow slow turns
        public bool HighPassEnabled => (registers[Ctrl5] & 0x10) != 0;

        private bool Powered => (registers[Ctrl1] & 0x08) != 0;

        private bool selected;
        private bool addressNext;
        private bool reading;
        private bool increment;
        private int address;
        private Random random;

        private readonly byte[] registers = new byte[0x40];
        private readonly short[] sample = new short[3];

        private const int WhoAmIRegister = 0x0F;
        private const int Ctrl1 = 0x20;
        private const int Ctrl4 = 0x23;
        private const int Ctrl5 = 0x24;
        private const int StatusRegister = 0x27;
        private const int OutXLow = 0x28;
        private const int NoiseSeed = 4210;
    }
}
