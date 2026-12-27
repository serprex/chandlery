#[derive(Clone, Debug, PartialEq)]
pub struct Circle(pub f64);

pub fn area(r: f64) -> String {
    format!("{:.3} {:?}", std::f64::consts::PI * r * r, Circle(r).clone())
}
