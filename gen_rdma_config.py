import sys

# Always use defaults - RDMA is optional
def write_config(path: str):
    lines: list = []
    with open(path, 'w') as f:
        lines.append('erpc.phy_port=1\n')
        lines.append('rdma.dev_name=mlx5_0\n')
        lines.append('eth.dev_name=lo0\n')
        lines.append('rdma.ip_port_ctrl=8011\n')
        f.writelines(lines)


if __name__ == '__main__':
    cfg_path = sys.argv[1]
    write_config(cfg_path)
