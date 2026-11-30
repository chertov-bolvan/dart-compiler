package dart_objects;

public class DartDouble extends DartNum {

    private final double value;
    public final double infinity = Double.POSITIVE_INFINITY;
    public final double negativeInfinity = Double.NEGATIVE_INFINITY;
    public final double maxFinite = Double.MAX_VALUE;
    public final double minPositive = Double.MIN_VALUE; // в дарт число 5e, а тут 4.9e
    public final double nan = Double.NaN;

    DartDouble(double value) {
        this.value = value;
    }


    @Override
    public DartDouble toDouble() {
        return this;
    }

    @Override
    public DartString dartToString() {
        return new DartString(Double.toString(value));
    }




    @Override
    double doubleValue() {
        return value;
    }
}
