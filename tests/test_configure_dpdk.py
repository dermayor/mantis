"""tests configure_dpdk.sh on a fake /sys, without root and without touching the computer.
usage: test_configure_dpdk.py <path to configure_dpdk.sh>

The kernel's side (drivers changing when something is written to /sys) is played by a thread. It only does what was seen
on a real kernel in a virtual machine."""
import os
import subprocess
import sys
import tempfile
import threading
import time
import unittest

SCRIPT = os.path.abspath(sys.argv.pop(1))
RADIO, INTERNET, MELLANOX = "0000:01:00.0", "0000:02:00.0", "0000:03:00.0"
CONFIG = "root/.config/uhd.conf"


class FakeComputer:
    def __init__(self, root):
        self.root = root
        self.interfaces = {}
        self.refuse_vfio = False
        for path in ("sys/class/net", "sys/bus/pci/drivers", "sys/kernel/iommu_groups/1/devices", "proc/sys/vm", "bin"):
            os.makedirs(self.path(path))
        self.write("sys/bus/pci/drivers_probe", "")
        self.write("proc/meminfo", "MemAvailable:    8000000 kB\nHugepagesize:       2048 kB\n")
        self.write("proc/sys/vm/nr_hugepages", "10\n")
        self.add_card(RADIO, "enp1s0", "ixgbe", "AA:bb:cc:00:00:01")
        self.add_card(INTERNET, "enp2s0", "virtio-pci", "aa:bb:cc:00:00:02", nested=True)
        self.add_card(MELLANOX, "enp3s0", "mlx5_core", "aa:bb:cc:00:00:03")
        self.set_network({"enp2s0": "default via 10.0.0.1"}, {"enp1s0": "192.168.40.1"}, [])
        self.running = True
        self.thread = threading.Thread(target=self.run_kernel)
        self.thread.start()

    def stop(self):
        self.running = False
        self.thread.join()

    def path(self, *parts):
        return os.path.join(self.root, *parts)

    def write(self, path, text):
        os.makedirs(os.path.dirname(self.path(path)), exist_ok=True)
        with open(self.path(path), "w") as file:
            file.write(text)

    def read(self, path):
        with open(self.path(path)) as file:
            return file.read()

    def exists(self, path):
        return os.path.exists(self.path(path))

    def add_card(self, pci, interface, driver, mac, nested=False):
        device = f"sys/devices/{pci}"
        self.write(f"{device}/class", "0x020000\n")
        self.write(f"{device}/driver_override", "(null)\n")
        self.write(f"{device}/numa_node", "0\n" if driver == "mlx5_core" else "-1\n")
        os.makedirs(self.path("sys/bus/pci/devices"), exist_ok=True)
        os.symlink(self.path(device), self.path("sys/bus/pci/devices", pci))
        parent = f"{device}/virtio0" if nested else device
        self.interfaces[pci] = (interface, mac, parent, driver)
        self.bind(pci, driver)

    def driver(self, pci):
        link = self.path("sys/devices", pci, "driver")
        return os.path.basename(os.readlink(link)) if os.path.lexists(link) else None

    def bind(self, pci, driver):
        self.write(f"sys/bus/pci/drivers/{driver}/unbind", "")
        os.symlink(self.path("sys/bus/pci/drivers", driver), self.path("sys/devices", pci, "driver"))
        interface, mac, parent, original = self.interfaces[pci]
        if driver == original:
            self.write(f"sys/class/net/{interface}/address", mac + "\n")
            os.makedirs(self.path(parent), exist_ok=True)
            os.symlink(self.path(parent), self.path("sys/class/net", interface, "device"))

    def unbind(self, pci):
        interface = self.interfaces[pci][0]
        os.unlink(self.path("sys/devices", pci, "driver"))
        if self.exists(f"sys/class/net/{interface}"):
            os.unlink(self.path("sys/class/net", interface, "device"))
            os.unlink(self.path("sys/class/net", interface, "address"))
            os.rmdir(self.path("sys/class/net", interface))

    def run_kernel(self):
        while self.running:
            for driver in os.listdir(self.path("sys/bus/pci/drivers")):
                pci = self.read(f"sys/bus/pci/drivers/{driver}/unbind").strip()
                if pci:
                    self.write(f"sys/bus/pci/drivers/{driver}/unbind", "")
                    self.unbind(pci)
            pci = self.read("sys/bus/pci/drivers_probe").strip()
            if pci and self.driver(pci) is None:
                self.write("sys/bus/pci/drivers_probe", "")
                override = self.read(f"sys/devices/{pci}/driver_override").strip()
                driver = override if override not in ("", "(null)") else self.interfaces[pci][3]
                if driver != "vfio-pci" or not self.refuse_vfio:
                    self.bind(pci, driver)
            time.sleep(0.005)

    def set_network(self, routes, addresses, sessions):
        """what `ip` and `ss` say. routes and addresses are by interface, sessions are the local ends (address:port)"""
        script = '#!/bin/sh\ncase "$*" in\n'
        for interface, route in routes.items():
            script += f'"-4 route show table all dev {interface}") echo "{route}" ;;\n'
        for interface, address in addresses.items():
            script += f'"-o addr show dev {interface}") echo "2: {interface} inet {address}/24 scope global" ;;\n'
        self.write("bin/ip", script + "esac\n")
        lines = "".join(f"echo 'tcp 0 0 {session} 10.0.0.9:5000'\n" for session in sessions)
        self.write("bin/ss", "#!/bin/sh\n" + lines)
        for name in ("ip", "ss"):
            os.chmod(self.path("bin", name), 0o755)


class ConfigureDpdk(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.computer = FakeComputer(os.path.realpath(directory.name))
        self.addCleanup(self.computer.stop)

    def run_script(self, *args, answer="yes"):
        env = {**os.environ, "MANTIS_DPDK_ROOT": self.computer.root}
        env["PATH"] = self.computer.path("bin") + ":" + env["PATH"]
        result = subprocess.run(["bash", SCRIPT, *args], input=answer + "\n", env=env, text=True, capture_output=True)
        return result.returncode, result.stdout

    def configure(self, card=RADIO, *args, answer="yes"):
        return self.run_script("--card", card, "--ip", "192.168.40.1/24", *args, answer=answer)

    def check_untouched(self):
        self.assertEqual(self.computer.driver(RADIO), "ixgbe")
        self.assertEqual(self.computer.driver(INTERNET), "virtio-pci")
        self.assertEqual(self.computer.read("proc/sys/vm/nr_hugepages"), "10\n")
        self.assertFalse(self.computer.exists("etc/sysctl.d/60-mantis-dpdk.conf"))
        self.assertFalse(self.computer.exists("var/lib/mantis-dpdk"))

    def states(self):
        return {line.split("\t")[0]: line.split("\t")[3] for line in self.run_script("--list")[1].splitlines()}

    def test_configure_and_undo(self):
        self.computer.write(CONFIG, "[type=x300]\nfoo=bar\n")
        code, output = self.configure("enp1s0", "--memory", "512")
        self.assertEqual(code, 0, output)
        self.assertEqual(self.computer.driver(RADIO), "vfio-pci")
        self.assertEqual(self.computer.read("proc/sys/vm/nr_hugepages"), "256\n")
        self.assertIn("vm.nr_hugepages = 256", self.computer.read("etc/sysctl.d/60-mantis-dpdk.conf"))
        self.assertEqual(self.computer.read(f"sys/devices/{RADIO}/numa_node"), "0\n")
        config = self.computer.read(CONFIG)
        self.assertTrue(config.startswith("[type=x300]\nfoo=bar\n"))
        self.assertIn("[use_dpdk=1]\ndpdk_mtu=9000\ndpdk_corelist=0,1\n", config)
        self.assertIn("[dpdk_mac=aa:bb:cc:00:00:01]\ndpdk_lcore=1\ndpdk_ipv4=192.168.40.1/24\n", config)
        self.assertEqual(self.computer.read(CONFIG + ".before-dpdk"), "[type=x300]\nfoo=bar\n")
        self.assertEqual(self.states(), {RADIO: "ready", INTERNET: "busy", MELLANOX: "free"})

        code, output = self.run_script("--undo", answer="no")
        self.assertEqual(code, 1)
        self.assertEqual(self.computer.driver(RADIO), "vfio-pci")

        code, output = self.run_script("--undo")
        self.assertEqual(code, 0, output)
        self.assertEqual(self.computer.driver(RADIO), "ixgbe")
        self.assertEqual(self.computer.read("proc/sys/vm/nr_hugepages"), "10\n")
        self.assertEqual(self.computer.read(f"sys/devices/{RADIO}/numa_node"), "-1\n")
        self.assertEqual(self.computer.read(CONFIG), "[type=x300]\nfoo=bar\n")
        self.assertFalse(self.computer.exists("etc/sysctl.d/60-mantis-dpdk.conf"))
        self.assertIn("nothing to undo", self.run_script("--undo")[1])

    def test_two_cards(self):
        self.assertEqual(self.configure()[0], 0)
        self.assertEqual(self.configure(MELLANOX)[0], 0)
        self.assertEqual(self.computer.driver(MELLANOX), "mlx5_core")  # shared with linux
        self.assertEqual(self.configure()[0], 0)  # again, must not appear twice
        config = self.computer.read(CONFIG)
        self.assertEqual(config.count("[use_dpdk=1]"), 1)
        self.assertEqual(config.count("dpdk_mac="), 2)
        self.assertIn("dpdk_corelist=0,1,2\n", config)
        self.assertEqual(self.run_script("--undo")[0], 0)
        self.assertFalse(self.computer.exists(CONFIG))  # there was none
        self.assertEqual(self.computer.driver(RADIO), "ixgbe")
        # known to be -1 even though it was run twice, and never touched if the computer does tell
        self.assertEqual(self.computer.read(f"sys/devices/{RADIO}/numa_node"), "-1\n")
        self.assertEqual(self.computer.read(f"sys/devices/{MELLANOX}/numa_node"), "0\n")

    def test_only_yes_is_accepted(self):
        for answer in ("", "y", "no", "YES"):
            self.assertEqual(self.configure(answer=answer)[0], 1)
            self.check_untouched()

    def test_never_takes_a_connection(self):
        computer = self.computer
        self.assertIn("internet", self.configure(INTERNET)[1])  # its interface isn't right below the pci device
        self.check_untouched()
        for session in ("192.168.40.1:22", "[::ffff:192.168.40.1]:22"):
            computer.set_network({}, {"enp1s0": "192.168.40.1"}, [session])
            self.assertIn("SSH", self.configure()[1])
            self.check_untouched()
        computer.set_network({"enp1s0": "10.9.0.0/16 via 192.168.40.2"}, {}, [])
        self.assertIn("network connection", self.configure()[1])
        self.check_untouched()
        computer.set_network({}, {}, [])
        for name, reason in (("master", "bridge"), ("upper_vlan9", "vlan9")):
            link = computer.path("sys/class/net/enp1s0", name)
            os.symlink("/dev/null", link)
            self.assertIn(reason, self.configure()[1])
            os.unlink(link)
            self.check_untouched()
        computer.write("bin/ss", "#!/bin/sh\nexit 1\n")  # can't tell, so better not
        self.assertIn("can't tell", self.configure()[1])
        self.check_untouched()

    def test_failure_gives_the_card_back(self):
        self.computer.refuse_vfio = True

        code, output = self.configure()
        self.assertEqual(code, 1)
        self.assertIn("has its old driver again", output)
        self.assertEqual(self.computer.driver(RADIO), "ixgbe")
        self.assertEqual(self.computer.read("proc/sys/vm/nr_hugepages"), "10\n")
        self.assertFalse(self.computer.exists(CONFIG))

    def test_undo_while_in_use(self):
        self.assertEqual(self.configure()[0], 0)
        self.computer.write("proc/42/comm", "mantis-tui\n")
        os.makedirs(self.computer.path("proc/42/fd"))
        os.symlink("/dev/vfio/14", self.computer.path("proc/42/fd/7"))
        self.assertIn("mantis-tui (process 42)", self.run_script("--undo")[1])
        self.assertEqual(self.computer.driver(RADIO), "vfio-pci")
        os.unlink(self.computer.path("proc/42/fd/7"))
        self.computer.write("dev/hugepages/rtemap_0", "")  # left behind, would keep the memory
        self.assertEqual(self.run_script("--undo")[0], 0)
        self.assertFalse(self.computer.exists("dev/hugepages/rtemap_0"))

    def test_refuses_bad_input(self):
        for args in (["--ip", "1.2.3.4"], ["--ip", "1.2.3.4/24", "--memory", "9x"], ["--ip", "1.2.3.4/24", "--memory", "7000"]):
            self.assertEqual(self.run_script("--card", RADIO, *args)[0], 1)
        self.assertEqual(self.configure("eth9")[0], 1)
        self.check_untouched()

    def test_needs_an_iommu(self):
        os.rmdir(self.computer.path("sys/kernel/iommu_groups/1/devices"))
        os.rmdir(self.computer.path("sys/kernel/iommu_groups/1"))
        self.assertIn("IOMMU is off", self.configure()[1])
        self.check_untouched()

    def test_keeps_settings_of_the_user(self):
        self.computer.write(CONFIG, "[use_dpdk=1]\ndpdk_mtu=1500\n")
        self.assertIn("already has settings", self.configure()[1])
        self.check_untouched()
        self.assertEqual(self.computer.read(CONFIG), "[use_dpdk=1]\ndpdk_mtu=1500\n")

    def test_uses_the_old_uhd_config(self):
        self.computer.write("root/.uhd/uhd.conf", "[a=b]\n")  # uhd would ignore it once there is one in .config
        self.assertEqual(self.configure()[0], 0)
        self.assertFalse(self.computer.exists(CONFIG))
        self.assertIn("dpdk_mac", self.computer.read("root/.uhd/uhd.conf"))


if __name__ == "__main__":
    unittest.main()
